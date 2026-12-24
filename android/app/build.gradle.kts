@file:Suppress("UnstableApiUsage")

import javax.inject.Inject

plugins {
    alias(libs.plugins.android.application)
    alias(libs.plugins.kotlin.parcelize)
    alias(libs.plugins.compose.compiler)
}

/**
 * The version code Android compares an update against, from the version name: 1.1.2 is 1010299,
 * its release candidates and test kits (1.1.2-rc.8, 1.1.2-kit.2) come before it (1010208,
 * 1010202), and every later version after. Android installs an update only over an older code.
 */
fun versionCodeOf(name: String): Int {
    val m = Regex("""^(\d+)\.(\d+)\.(\d+)(?:-[a-z]+\.(\d+))?$""").matchEntire(name)
        ?: error("versionName $name is not major.minor.patch, or that with -rc.N or -kit.N")
    val g = m.groupValues
    val pre = if (g[4].isEmpty()) 99 else g[4].toInt()
    require(pre in 0..99 && g[2].toInt() < 100 && g[3].toInt() < 100) { "versionName $name is out of range" }
    return ((g[1].toInt() * 100 + g[2].toInt()) * 100 + g[3].toInt()) * 100 + pre
}

// The release key, from the environment: release.yml puts the project's keystore there from the
// repository's secrets for a tag, and a throwaway one for a pull request that changes it
// (android/README.md, "Releases and signing"). Without it the release build is unsigned. A key
// is never in the tree (.gitignore).
val releaseKeystore: String? = providers.environmentVariable("ANDROID_KEYSTORE").orNull

android {
    val sdkMin = 23
    val sdkTarget = 36

    // EtchDroid's, which its code and its resources' R class are in
    namespace = "eu.depau.etchdroid"
    compileSdk = sdkTarget

    defaultConfig {
        applicationId = "com.zyperos.installer"
        minSdk = sdkMin
        targetSdk = sdkTarget
        // ZyperOS's version, written by tools/set-version.sh and held by tools/check-version.sh
        versionName = "1.1.3-brickfreeze.2"
        versionCode = versionCodeOf(versionName!!)
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
        vectorDrawables {
            useSupportLibrary = true
        }
    }
    signingConfigs {
        if (releaseKeystore != null) {
            create("release") {
                storeFile = file(releaseKeystore)
                storePassword = providers.environmentVariable("ANDROID_KEYSTORE_PASSWORD").get()
                keyAlias = providers.environmentVariable("ANDROID_KEY_ALIAS").get()
                keyPassword = providers.environmentVariable("ANDROID_KEY_PASSWORD").get()
            }
        }
    }
    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
            signingConfig = signingConfigs.findByName("release")
        }
        debug {
            isMinifyEnabled = false
            isPseudoLocalesEnabled = true
        }
    }
    packaging {
        resources {
            excludes += "META-INF/AL2.0"
            excludes += "META-INF/LGPL2.1"
            excludes += "META-INF/licenses/ASM"
            excludes += "META-INF/libaums_release.kotlin_module"
            excludes += "win32-x86/attach_hotspot_windows.dll"
            excludes += "win32-x86-64/attach_hotspot_windows.dll"
        }
    }
    compileOptions {
        encoding = "UTF-8"
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    buildFeatures {
        compose = true
        buildConfig = true
    }
}

kotlin {
    compilerOptions {
        jvmTarget = org.jetbrains.kotlin.gradle.dsl.JvmTarget.JVM_17
    }
}

/**
 * Design files the app shows, copied at build time from where they are made, under the names
 * Android wants, into build/generated. The app keeps no copy of them in src/main: change them
 * where they are made, and build.
 */
abstract class DesignFiles : DefaultTask() {
    /** The repository's root, which each file's path in [places] is under */
    @get:Internal
    abstract val repo: DirectoryProperty

    /** Each file's place in [outputDir], by its path under [repo] */
    @get:Input
    abstract val places: MapProperty<String, String>

    /** The files themselves, so a change to one copies them again */
    @get:InputFiles
    @get:PathSensitive(PathSensitivity.RELATIVE)
    abstract val sources: ConfigurableFileCollection

    @get:OutputDirectory
    abstract val outputDir: DirectoryProperty

    @get:Inject
    abstract val fs: FileSystemOperations

    @TaskAction
    fun copy() {
        val root = repo.get()
        val all = places.get()
        fs.sync {
            into(outputDir.get().asFile)
            for ((src, dst) in all) {
                from(root.file(src)) {
                    into(dst.substringBeforeLast('/'))
                    rename { dst.substringAfterLast('/') }
                }
            }
        }
    }
}

// The repository's root: design/, res/web and site/ are there
val repoDir: Directory = layout.projectDirectory.dir(file("../..").path)

// The font, Lexend in its two weights (design/fonts/menu.ttf and title.ttf)
val designRes = tasks.register<DesignFiles>("designRes") {
    val root = repoDir
    repo.set(root)
    places.putAll(mapOf(
        "design/fonts/menu.ttf" to "font/lexend_regular.ttf",
        "design/fonts/title.ttf" to "font/lexend_semibold.ttf",
    ))
    sources.from(places.map { m -> m.keys.map { root.file(it) } })
}

// The font's license, Zyper on the finished screen (the web page's pixel art, from
// design/tools/genzyper.py), and the site's list of handhelds with their posters, for the
// Handheld step, in the site's own layout
val designAssets = tasks.register<DesignFiles>("designAssets") {
    val root = repoDir
    val posters = fileTree(root.dir("design/handhelds/models")) { include("*-poster.webp") }
    repo.set(root)
    places.putAll(mapOf(
        "design/fonts/OFL.txt" to "licenses/OFL-Lexend.txt",
        "res/web/zyper.svg" to "zyper/zyper.svg",
        "res/web/zyper-wrong.svg" to "zyper/zyper-wrong.svg",
        "res/web/zyper-land.svg" to "zyper/zyper-land.svg",
        "site/devices.json" to "3d/devices.json",
    ))
    places.putAll(provider { posters.files.associate { "design/handhelds/models/${it.name}" to "3d/models/${it.name}" } })
    sources.from(places.map { m -> m.keys.map { root.file(it) } })
}

androidComponents {
    onVariants { variant ->
        variant.sources.res?.apply {
            // The lockup at each density, which design/tools/export.py draws (make design)
            addStaticSourceDirectory(repoDir.dir("design/export/android/res").asFile.path)
            addGeneratedSourceDirectory(designRes, DesignFiles::outputDir)
        }
        variant.sources.assets?.addGeneratedSourceDirectory(designAssets, DesignFiles::outputDir)
    }
}

dependencies {
    implementation(libs.activity.compose)
    implementation(libs.compose.ui)
    implementation(libs.compose.ui.graphics)
    implementation(libs.compose.ui.tooling.preview)
    implementation(libs.core.ktx)
    implementation(libs.libaums.core)
    implementation(libs.lifecycle.runtime.ktx)
    implementation(libs.lifecycle.service)
    implementation(libs.localbroadcastmanager)
    implementation(libs.material)
    implementation(libs.material.icons.extended)
    implementation(libs.material3)
    // The card images' .xz, unpacked on the phone as they are written
    implementation(libs.xz)
    implementation(platform(libs.compose.bom))

    debugImplementation(libs.compose.ui.test.manifest)
    debugImplementation(libs.compose.ui.tooling)

    testImplementation(libs.junit4)

    androidTestImplementation(libs.compose.ui.test.junit4)
    androidTestImplementation(libs.espresso.core)
    androidTestImplementation(libs.test.runner)
    androidTestImplementation(platform(libs.compose.bom))
}
