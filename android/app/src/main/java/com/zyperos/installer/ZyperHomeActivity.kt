package com.zyperos.installer

import android.app.PendingIntent
import android.content.ActivityNotFoundException
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.graphics.Color as AColor
import android.hardware.usb.UsbManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.BackHandler
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.background
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.core.content.ContextCompat
import com.zyperos.installer.ui.Actions
import com.zyperos.installer.ui.InstallerScreen
import com.zyperos.installer.ui.Posters
import com.zyperos.installer.ui.ZyColors
import com.zyperos.installer.ui.zyColorScheme
import com.zyperos.installer.ui.zyTypography
import eu.depau.etchdroid.BuildConfig
import eu.depau.etchdroid.Intents
import eu.depau.etchdroid.getProgressUpdateIntent
import eu.depau.etchdroid.getStartJobIntent
import eu.depau.etchdroid.service.WorkerService
import eu.depau.etchdroid.ui.AboutActivity
import eu.depau.etchdroid.ui.ProgressActivity
import eu.depau.etchdroid.utils.broadcastReceiver
import eu.depau.etchdroid.utils.ktexts.registerExportedReceiver
import eu.depau.etchdroid.utils.ktexts.requestUsbPermission
import eu.depau.etchdroid.utils.ktexts.startForegroundServiceCompat
import kotlin.random.Random

/**
 * The installer's home: the desktop installer's page on a phone (Pages), in ZyperOS's design
 * (DESIGN.md): Beard or Salt & Pepper as the phone's theme says, Lexend, lime for the choice that
 * is on and the action, warning for what erases and what went wrong. Its card is a USB card reader
 * plugged into the phone: the readers are listed as they come and go, and Android asks the player
 * once a reader is chosen. The prepared image goes to the writer (WorkerService), whose screen
 * (ProgressActivity) goes on with the working and finished screens.
 */
class ZyperHomeActivity : ComponentActivity() {
    private val vm: ZyperViewModel by viewModels()

    private val pickImage =
        registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
            if (uri != null) vm.useImage(uri)
        }

    private lateinit var permissionIntent: PendingIntent

    /** A reader plugged in or out, or Android's answer for one: the list again */
    private val usbReceiver = broadcastReceiver { readers() }

    override fun onCreate(savedInstanceState: Bundle?) {
        enableEdgeToEdge(
            statusBarStyle = SystemBarStyle.auto(AColor.TRANSPARENT, AColor.TRANSPARENT),
            navigationBarStyle = SystemBarStyle.auto(AColor.TRANSPARENT, AColor.TRANSPARENT),
        )
        super.onCreate(savedInstanceState)
        // A first start: what earlier writes left (never while a write goes on, never the image
        // handed to the writer). The writer itself says when a card is written (Writes,
        // Preparer.written): never an intent, which another app could send
        if (savedInstanceState == null) vm.clean()
        // Android's answer comes back as this broadcast; the reader's state is asked of
        // UsbManager then, so the intent carries nothing and can't be changed
        permissionIntent = PendingIntent.getBroadcast(
            this, 0, Intent(Intents.USB_PERMISSION).setPackage(packageName),
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) PendingIntent.FLAG_IMMUTABLE else 0,
        )
        handle(intent)
        setContent {
            val dark = isSystemInDarkTheme()
            val z = if (dark) ZyColors.Dark else ZyColors.Light
            val posters = remember { runCatching { Posters.load(this) }.getOrNull() }
            MaterialTheme(colorScheme = zyColorScheme(dark), typography = zyTypography()) {
                val s by vm.state.collectAsState()
                val chosen = vm.pages.selected(s)
                // From the Card step on, the reader chosen: Android asked once, then its card read.
                // A later step asks only for a reader that went away and came back
                LaunchedEffect(s.step, chosen) {
                    val r = chosen ?: return@LaunchedEffect
                    if (s.step.ordinal < Step.CARD.ordinal || r.held) return@LaunchedEffect
                    if (!r.allowed && !r.asked) {
                        vm.asked(r.key)
                        vm.descriptor(r.key)?.let { requestUsbPermission(it.usbDevice, permissionIntent) }
                    } else if (r.allowed && r.card == null && !r.reading && r.error == null) {
                        vm.read(r.key)
                    }
                }
                LaunchedEffect(s.launch) { s.launch?.let { write(it, s) } }
                // The app's own update: Android's question, shown while the home is on screen
                val update by SelfUpdate.view.collectAsState()
                val ask by SelfUpdate.confirm.collectAsState()
                LaunchedEffect(ask) { ask?.let { askAndroid(it) } }
                BackHandler(enabled = s.screen == Screen.MAIN && vm.pages.flow(s).indexOf(s.step) > 0) { vm.back() }
                Box(Modifier.fillMaxSize().background(z.ground).safeDrawingPadding()) {
                    InstallerScreen(s, vm.pages, z, actions, BuildConfig.VERSION_NAME, posters, update)
                }
            }
        }
    }

    private val actions = object : Actions {
        override fun device(id: String) = vm.chooseDevice(id)
        override fun card(key: String) = vm.chooseCard(key)
        override fun action(a: Action) = vm.chooseAction(a)
        override fun board(id: String) = vm.chooseBoard(id)
        override fun panel(id: String) = vm.choosePanel(id)
        override fun motor() = vm.toggleMotor()
        override fun release() = vm.chooseRelease()
        override fun file() {
            val s = vm.state.value
            // An image file chosen before, while the release is: back to it; else the picker
            if (s.image != null && s.source == Source.RELEASE) vm.chooseFile() else pickImage.launch(arrayOf("*/*"))
        }
        override fun system(tag: String) = vm.toggleSystem(tag)
        override fun allSystems(apps: Boolean, on: Boolean) = vm.allSystems(apps, on)
        override fun tick(on: Boolean) = vm.tickErase(on)
        override fun next() = vm.next()
        override fun back() = vm.back()
        override fun go(step: Step) = vm.go(step)
        override fun stop() = vm.stop()
        override fun finished(ok: Boolean) = vm.finishedBack(ok)
        override fun about() = startActivity(Intent(this@ZyperHomeActivity, AboutActivity::class.java))
        override fun update() {
            when (SelfUpdate.view.value?.kind) {
                UpdateKind.AVAILABLE -> vm.downloadUpdate()
                UpdateKind.READY -> vm.installUpdate()
                UpdateKind.FAILED, UpdateKind.PAGE -> open(SelfUpdate.releasesPage(vm.data))
                else -> {}
            }
        }
    }

    /** Android's question before it puts the new app in place (SelfUpdate.answer) */
    private fun askAndroid(ask: Intent) {
        if (Writes.busy.get()) return SelfUpdate.hold(this)
        SelfUpdate.asked()
        try {
            startActivity(ask)
        } catch (e: ActivityNotFoundException) {
            open(SelfUpdate.releasesPage(vm.data))
        }
    }

    private fun open(url: String) {
        try {
            startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url)))
        } catch (_: ActivityNotFoundException) {
        }
    }

    override fun onResume() {
        super.onResume()
        SelfUpdate.resumed(this)
    }

    override fun onStart() {
        super.onStart()
        // The system's broadcasts only: no other app can add a reader to the list
        val filter = IntentFilter(UsbManager.ACTION_USB_DEVICE_ATTACHED).apply {
            addAction(UsbManager.ACTION_USB_DEVICE_DETACHED)
        }
        ContextCompat.registerReceiver(this, usbReceiver, filter, ContextCompat.RECEIVER_NOT_EXPORTED)
        registerExportedReceiver(usbReceiver, IntentFilter(Intents.USB_PERMISSION))
        readers()
    }

    override fun onStop() {
        super.onStop()
        unregisterReceiver(usbReceiver)
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        handle(intent)
    }

    /** Back from the writer's finished screen: Done, the next card; Back, the review again */
    private fun handle(intent: Intent?) {
        if (intent?.hasExtra(EXTRA_WRITTEN) == true) {
            vm.finishedBack(intent.getBooleanExtra(EXTRA_WRITTEN, false))
            intent.removeExtra(EXTRA_WRITTEN)
        }
        readers()
    }

    /** The readers plugged in now, whether Android lets the app use each, and whether the app keeps it */
    private fun readers() {
        val usb = getSystemService(USB_SERVICE) as UsbManager
        vm.readersNow(CardReaders.list(this).map { d ->
            Triple(d, usb.hasPermission(d.usbDevice), CardHold.holds(d.usbDevice.deviceName))
        })
    }

    /** The prepared image to the writer, for the reader chosen; the writer's screen goes on with the write */
    private fun write(p: PreparedImage, s: UiState) {
        val plan = vm.pages.plan(s)
        val device = vm.descriptor(s.cardKey)
        if (plan == null || device == null || !vm.pages.ready(s)) return vm.interrupted()
        vm.launched()
        if (Writes.busy.get()) return
        if (plan.action == Action.UPDATE) {
            UpdateRegistry.arm(UpdateJob(p.name, p.handheld.updateSkip, vm.data.updateThrough, p.handheld.bootLabel))
        } else {
            UpdateRegistry.clear()
        }
        // A reader kept from the last write goes back to the writer, which claims it itself
        CardHold.release()
        Writes.handed = Handed(plan, vm.pages.flow(s))
        val uri = ImageProvider.serve(this, ImageProvider.Served(p.head, p.headLen, p.size, p.name, p.source))
        val jobId = Random.nextInt()
        startForegroundServiceCompat(getStartJobIntent(uri, device, jobId, 0, false, this, WorkerService::class.java))
        startActivity(getProgressUpdateIntent(uri, device, jobId, 0f, 0, 0, false, this, ProgressActivity::class.java))
        @Suppress("DEPRECATION")
        overridePendingTransition(0, 0)
    }

    companion object {
        /** How the writer's finished screen ended: true for Done, false for Back */
        const val EXTRA_WRITTEN = "com.zyperos.installer.WRITTEN"

        /** The home, on top of the writer's screen: after a card is written, or to start again */
        fun intent(ctx: Context, written: Boolean? = null): Intent =
            Intent(ctx, ZyperHomeActivity::class.java).apply {
                flags = Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TOP or Intent.FLAG_ACTIVITY_SINGLE_TOP
                if (written != null) putExtra(EXTRA_WRITTEN, written)
            }
    }
}
