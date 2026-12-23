package com.zyperos.installer

import android.app.Application
import android.net.Uri
import android.provider.OpenableColumns
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.zyperos.installer.core.CoreException
import com.zyperos.installer.core.HomeFile
import com.zyperos.installer.core.ImageHead
import com.zyperos.installer.core.ReleaseTag
import eu.depau.etchdroid.BuildConfig
import eu.depau.etchdroid.R
import eu.depau.etchdroid.massstorage.UsbMassStorageDeviceDescriptor
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import java.io.File
import java.io.FileOutputStream
import java.io.IOException

/**
 * The installer's pages (Pages: the desktop installer's steps and rules) and what they ask the
 * phone for: the card readers and what their cards have (CardReaders), the latest release
 * (Releases), the player's image file checked, and the image made ready (Preparer) before the
 * writer takes it. The release's image is used only against its checksum; an image file only when
 * it is ZyperOS for the handheld picked.
 */
class ZyperViewModel(app: Application) : AndroidViewModel(app) {
    val data = ZyperData.get(app)
    val pages = Pages(data)

    private val _state = MutableStateFlow(UiState())
    val state: StateFlow<UiState> = _state.asStateFlow()

    /** Each reader's USB descriptor, by its key: what the writer and the card's reading open */
    private var descriptors: Map<String, UsbMassStorageDeviceDescriptor> = emptyMap()

    private var preparing: Job? = null
    private var imageJob: Job? = null

    init {
        findRelease()
        viewModelScope.launch(Dispatchers.IO) { SelfUpdate.look(app, data) }
    }

    private fun set(f: (UiState) -> UiState) = _state.update { pages.settle(f(it)) }

    fun descriptor(key: String?): UsbMassStorageDeviceDescriptor? = key?.let { descriptors[it] }

    // ---- the steps ----------------------------------------------------------------------------

    fun chooseDevice(id: String) = set { pages.setDevice(it, id) }

    fun chooseAction(a: Action) = set { it.copy(action = a) }

    fun chooseBoard(id: String) = set { it.copy(board = id) }

    fun choosePanel(id: String) = set { it.copy(panel = id) }

    fun toggleMotor() = set { it.copy(motor = !it.motor) }

    fun chooseRelease() = set { it.copy(source = Source.RELEASE, imageError = null) }

    /** The image file chosen before, chosen again */
    fun chooseFile() = set { it.copy(source = Source.FILE) }

    fun toggleSystem(tag: String) = set {
        it.copy(systemsOff = if (tag in it.systemsOff) it.systemsOff - tag else it.systemsOff + tag)
    }

    /** A group's All or None: the systems, or the engines and apps */
    fun allSystems(apps: Boolean, on: Boolean) = set { s ->
        val tags = data.systems.filter { it.app == apps }.map { it.tag }
        s.copy(systemsOff = if (on) s.systemsOff - tags.toSet() else s.systemsOff + tags)
    }

    fun tickErase(on: Boolean) = set { it.copy(eraseFor = if (on) pages.eraseKey(pages.selected(it)) else null) }

    fun next() {
        val s = _state.value
        if (s.step == Step.REVIEW && pages.blocker(s) == null) return begin()
        set { pages.next(it) }
        arrive()
    }

    fun back() {
        set { pages.back(it) }
        arrive()
    }

    fun go(step: Step) {
        set { pages.go(it, step) }
        arrive()
    }

    /**
     * A step shown: GitHub asked again for the release when it couldn't answer before, and the
     * card read again for the review, so it names the card in the reader now (a reader stays
     * plugged in while its card is swapped)
     */
    private fun arrive() {
        val s = _state.value
        if (s.step == Step.SOURCE && s.release == null && s.releaseError != null) findRelease()
        if (s.step == Step.REVIEW) pages.selected(s)?.let { if (it.allowed && !it.reading) read(it.key) }
    }

    // ---- the card readers ---------------------------------------------------------------------

    /**
     * The readers plugged in now, each with whether Android lets the app use it and whether the
     * app keeps it since its last write. What was read of one stays while it stays plugged in
     */
    fun readersNow(now: List<Triple<UsbMassStorageDeviceDescriptor, Boolean, Boolean>>) {
        descriptors = now.associate { (d, _, _) -> d.usbDevice.deviceName to d }
        set { s ->
            val readers = now.map { (d, allowed, held) ->
                val key = d.usbDevice.deviceName
                val was = s.readers.firstOrNull { it.key == key }
                (was ?: Reader(key = key, name = CardReaders.nameOf(d), id = identity(d))).copy(
                    allowed = allowed,
                    held = held,
                    // Read again once it is let go of, or allowed again
                    card = if (allowed && !held) was?.card else null,
                    error = if (allowed && !held) was?.error else null,
                )
            }
            pages.readersChanged(s, readers)
        }
    }

    /** What a reader says it is: no serial number, which Android gives only once the app may use it */
    private fun identity(d: UsbMassStorageDeviceDescriptor): String {
        val u = d.usbDevice
        return listOf(d.vidpid, u.version, u.manufacturerName, u.productName, d.usbInterface?.id).joinToString("|")
    }

    /** A reader chosen: Android is asked again for it if it said no before */
    fun chooseCard(key: String) = set { s ->
        val t = s.copy(cardKey = key, readers = s.readers.map { if (it.key == key && !it.allowed) it.copy(asked = false) else it })
        pages.cardChanged(t)
    }

    /** Android was asked whether the app may use this reader */
    fun asked(key: String) = set { s -> s.copy(readers = s.readers.map { if (it.key == key) it.copy(asked = true) else it }) }

    /** The card in a reader the app may use, read: what is on it (CardReaders.read) */
    fun read(key: String) {
        val d = descriptors[key] ?: return
        if (Writes.busy.get()) return
        set { s -> s.copy(readers = s.readers.map { if (it.key == key) it.copy(reading = true, error = null) else it }) }
        viewModelScope.launch(Dispatchers.IO) {
            val (card, error) = try {
                CardReaders.read(getApplication(), d, data) to null
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                null to CardReaders.why(e)
            }
            set { s ->
                val readers = s.readers.map {
                    if (it.key == key) it.copy(reading = false, card = card, error = error) else it
                }
                pages.readersChanged(s, readers)
            }
        }
    }

    // ---- which ZyperOS ------------------------------------------------------------------------

    /**
     * The release this app writes (Releases.mine: the latest, or a release candidate's or a test kit's
     * own), and the handhelds it has a card image for. No release: the image file is the way
     */
    private fun findRelease() {
        set { it.copy(releaseError = null) }
        viewModelScope.launch(Dispatchers.IO) {
            try {
                val release = Releases.mine(data)
                val devices = data.handhelds.filter { release.imageFor(data.imageOf(it)) != null }.map { it.id }.toSet()
                val own = ReleaseTag.own(BuildConfig.VERSION_NAME) != null
                set { it.copy(release = ReleaseInfo(release.tag.removePrefix("v"), devices, release, own), releaseError = null) }
            } catch (e: Exception) {
                if (e is CancellationException) throw e
                set {
                    it.copy(
                        releaseError = Res(R.string.zy_release_error, e.message ?: e.javaClass.simpleName),
                        source = if (it.source == Source.RELEASE && it.image != null) Source.FILE else it.source,
                    )
                }
            }
        }
    }

    /**
     * The player's image file, checked as the desktop's check_image does: ZyperOS's, and for
     * which handheld. An .img.xz is copied into the app's cache first and read from there as a
     * download is; a plain .img is read where it is
     */
    fun useImage(uri: Uri) {
        val app = getApplication<Application>()
        imageJob?.cancel()
        imageJob = viewModelScope.launch(Dispatchers.IO) {
            var name: String? = null
            var size = -1L
            try {
                app.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE), null, null, null)?.use { c ->
                    if (c.moveToFirst()) {
                        if (!c.isNull(0)) name = c.getString(0)
                        if (!c.isNull(1)) size = c.getLong(1)
                    }
                }
                val n = name ?: "?"
                set { it.copy(source = Source.FILE, image = null, imageError = null, imageChecking = n, imageDone = 0, imageTotal = size) }
                val (ref, shown) = when {
                    n.endsWith(".img.xz", ignoreCase = true) -> {
                        val file = File(Preparer.imagesDir(app), "picked.img.xz")
                        copy(uri, file, size) { d, t ->
                            ensureActive()
                            set { it.copy(imageDone = d, imageTotal = t) }
                        }
                        SourceRef.Xz(file.path) to n.dropLast(3)
                    }
                    n.endsWith(".img", ignoreCase = true) && size > 0 -> SourceRef.Plain(uri.toString(), size) to n
                    else -> throw NotAnImage(n)
                }
                val image = ref.open(app)
                val found = ImageHead.deviceOf(image, data) ?: throw NotZyperos(n)
                set {
                    it.copy(
                        image = ImageInfo(shown, found.id, image.size(), ref), imageChecking = null, imageError = null,
                        source = Source.FILE,
                    )
                }
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                val why: Words = when (e) {
                    is NotAnImage -> Res(R.string.zy_err_not_an_image, e.message ?: "")
                    is NotZyperos -> Res(R.string.zy_image_not_zyperos, e.message ?: "")
                    is CoreException -> Res(R.string.zy_err_image, e.detail)
                    else -> Res(R.string.zy_err_other, e.message ?: e.javaClass.simpleName)
                }
                set { it.copy(image = null, imageChecking = null, imageError = why, source = Source.FILE) }
            }
        }
    }

    private fun copy(uri: Uri, dest: File, size: Long, progress: Bytes) {
        val app = getApplication<Application>()
        dest.parentFile?.mkdirs()
        val input = app.contentResolver.openInputStream(uri) ?: throw IOException("The image file can't be opened")
        input.use { i ->
            FileOutputStream(dest).use { o ->
                val buf = ByteArray(1 shl 20)
                var done = 0L
                while (true) {
                    val k = i.read(buf)
                    if (k < 0) break
                    o.write(buf, 0, k)
                    done += k
                    progress(done, size)
                }
                o.fd.sync()
            }
        }
    }

    /** The file picked is not a card image this reads */
    class NotAnImage(name: String) : IOException(name)

    /** The image has no ZyperOS boot partition */
    class NotZyperos(name: String) : IOException(name)

    // ---- the app's own update -----------------------------------------------------------------

    /** The header's Update to 1.1.3: the new app downloaded and checked (SelfUpdate) */
    fun downloadUpdate() {
        val app = getApplication<Application>()
        viewModelScope.launch(Dispatchers.IO) { SelfUpdate.download(app, data) }
    }

    /** The header's Install 1.1.3: the checked app handed to Android, which asks */
    fun installUpdate() {
        val app = getApplication<Application>()
        viewModelScope.launch(Dispatchers.IO) { SelfUpdate.install(app) }
    }

    // ---- the write ----------------------------------------------------------------------------

    /** A card is being written: no other image is made ready or handed to the writer meanwhile */
    private fun busy(): Boolean = Writes.busy.get()

    /**
     * The review's button: the image made ready for this card (the release's, downloaded against
     * its checksum, or the player's file), then handed to the writer ([launch])
     */
    private fun begin() {
        val s = _state.value
        if (s.step != Step.REVIEW || pages.blocker(s) != null) return
        val plan = pages.plan(s) ?: return
        if (busy()) {
            set { it.copy(screen = Screen.FINISHED, work = null, finished = Finished(false, message = Res(R.string.zy_err_busy), plan = plan)) }
            return
        }
        val h = pages.handheld(s.device) ?: return
        val app = getApplication<Application>()
        val home = HomeFile.text(data.systems.map { it.tag }, plan.systemsOff, data.home.key)
        set { it.copy(screen = Screen.WORKING, work = Work(plan, s.cardKey), finished = null) }
        preparing = viewModelScope.launch(Dispatchers.IO) {
            val progress: StageProgress = { stage, done, total ->
                ensureActive()
                _state.update { it.copy(work = it.work?.copy(stage = stage, done = done, total = total)) }
            }
            try {
                val prepared = if (s.source == Source.FILE) {
                    val img = s.image ?: throw IOException("No image file")
                    Preparer.prepare(app, data, h, img.ref, img.name, plan.writes, plan.panel, plan.keepLines, home, progress)
                } else {
                    val release = s.release?.release ?: throw IOException("No release")
                    // A handheld another's image carries (the Brick Pro) is written with that image
                    val asset = release.imageFor(data.imageOf(h)) ?: throw NoImage(h.name)
                    val sum = Releases.sumFor(data, release, asset)
                    val file = File(Preparer.imagesDir(app), asset.name)
                    // One already here from an earlier try is used when it is still this image
                    val kept = file.isFile && file.length() == asset.size &&
                        Preparer.sha256(file) { d, t -> progress(Stage.CHECK, d, t) } == sum
                    if (!kept) Releases.download(asset, sum, file) { d, t -> progress(Stage.DOWNLOAD, d, t) }
                    Preparer.prepare(app, data, h, SourceRef.Xz(file.path), asset.name.removeSuffix(".xz"), plan.writes, plan.panel, plan.keepLines, home, progress)
                }
                set { it.copy(launch = prepared) }
            } catch (e: CancellationException) {
                set { it.copy(screen = Screen.FINISHED, work = null, finished = Finished(false, cancelled = true, plan = plan)) }
            } catch (e: Exception) {
                set { it.copy(screen = Screen.FINISHED, work = null, finished = Finished(false, message = why(e), plan = plan)) }
            }
        }
    }

    /** The prepared image went to the writer, which says the rest on its own screen */
    fun launched() = set { it.copy(launch = null, screen = Screen.MAIN, work = null) }

    /** The reader went away while the image was made ready, back or not: nothing was written, and it says so */
    fun interrupted() = set { s ->
        s.copy(
            launch = null, screen = Screen.FINISHED, work = null,
            finished = Finished(false, message = pages.problem(s, Step.CARD)?.text ?: Res(R.string.zy_card_gone), plan = s.work?.plan),
        )
    }

    /** Stop: nothing is written while the image is made ready */
    fun stop() {
        _state.update { it.copy(work = it.work?.copy(stopping = true)) }
        preparing?.cancel()
    }

    /**
     * The finished screen's button, here or after the writer's: Done is the next card, for the
     * same handheld; Back (a stop, a problem) is the review again, every choice as it was
     */
    fun finishedBack(ok: Boolean) = set { s ->
        if (ok) {
            s.copy(
                screen = Screen.MAIN, finished = null, work = null, cardKey = null, action = null,
                step = Step.CARD, reached = Step.CARD.ordinal, eraseFor = null,
            )
        } else {
            s.copy(screen = Screen.MAIN, finished = null, work = null, step = Step.REVIEW, eraseFor = null)
        }
    }

    /** The release has no image for the handheld */
    class NoImage(name: String) : IOException(name)

    private fun why(e: Exception): Words = when (e) {
        is CoreException -> Res(
            when (e.kind) {
                CoreException.Kind.IMAGE -> R.string.zy_err_image
                CoreException.Kind.WRONG_IMAGE -> R.string.zy_err_wrong_image
                CoreException.Kind.CLOSED_LIST -> R.string.zy_err_closed_list
                CoreException.Kind.CLOSED_GET -> R.string.zy_err_closed_get
                CoreException.Kind.CLOSED_WRONG -> R.string.zy_err_closed_wrong
                CoreException.Kind.NO_ROOM -> R.string.zy_err_no_room
                CoreException.Kind.NO_OVERLAY -> R.string.zy_err_no_overlay
                CoreException.Kind.OLDER -> R.string.zy_err_older
                CoreException.Kind.KEPT_VALUE -> R.string.zy_err_kept_value
                CoreException.Kind.KEPT_OLDER -> R.string.zy_err_kept_older
                CoreException.Kind.READ_BACK -> R.string.zy_err_read_back
                CoreException.Kind.CHECKSUM -> R.string.zy_err_checksum
                null -> R.string.zy_err_other
            },
            e.detail,
        )
        // A release candidate's or a test kit's app writes its own release (Releases.mine)
        is NoImage -> if (ReleaseTag.own(BuildConfig.VERSION_NAME) != null)
            Res(R.string.zy_err_no_image_own, BuildConfig.VERSION_NAME, e.message ?: "")
        else Res(R.string.zy_err_no_image, e.message ?: "")
        // GitHub's answer not what a release is; the file picked no longer readable
        else -> Res(R.string.zy_err_other, e.message ?: e.javaClass.simpleName)
    }

    /** What earlier writes left in the cache (Preparer.clean: nothing while a write goes on) */
    fun clean() {
        val app = getApplication<Application>()
        viewModelScope.launch(Dispatchers.IO) { Preparer.clean(app) }
    }
}
