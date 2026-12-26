plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}

android {
    namespace = "dev.velqios.desktop"
    compileSdk = 36
    buildToolsVersion = "36.0.0"

    defaultConfig {
        applicationId = "dev.velqios.desktop.mobile"
        minSdk = 29
        targetSdk = 36
        versionCode = 205
        versionName = "0.2.4"

        ndk {
            abiFilters += listOf("arm64-v8a")
        }

        externalNativeBuild {
            cmake {
                cppFlags += listOf("-std=c++17", "-O2", "-Wall", "-Wextra")
                arguments += listOf("-DANDROID_STL=c++_static")
            }
        }
    }

    // Signing is opt-in via environment only: no default keystore path and no
    // default passwords. Without all three variables the release build stays
    // unsigned (as in CI) and must be signed offline with the published
    // VelqiOS Desktop Mobile key before it can update an installed build.
    val velqiKeystorePath = System.getenv("VELQI_KEYSTORE_PATH")?.takeIf { it.isNotBlank() }
    val velqiKeystorePass = System.getenv("VELQI_KEYSTORE_PASS")?.takeIf { it.isNotBlank() }
    val velqiKeyPass = System.getenv("VELQI_KEY_PASS")?.takeIf { it.isNotBlank() }
    val velqiSigningReady = velqiKeystorePath != null && velqiKeystorePass != null &&
        velqiKeyPass != null && file(velqiKeystorePath).exists()
    if (velqiSigningReady) {
        signingConfigs {
            create("velqiRelease") {
                storeFile = file(velqiKeystorePath!!)
                storePassword = velqiKeystorePass!!
                keyAlias = System.getenv("VELQI_KEY_ALIAS")?.takeIf { it.isNotBlank() } ?: "velqi"
                keyPassword = velqiKeyPass!!
            }
        }
    }

    buildTypes {
        debug {
            isMinifyEnabled = false
        }
        release {
            isMinifyEnabled = false
            isShrinkResources = false
            if (velqiSigningReady) {
                signingConfig = signingConfigs.getByName("velqiRelease")
            }
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    kotlinOptions {
        jvmTarget = "17"
    }

    buildFeatures {
        compose = true
        buildConfig = true
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    packaging {
        jniLibs {
            // Required so Android extracts libproot.so and libproot-loader.so into nativeLibraryDir
            // where Android 10-16 SELinux permits execve() on targetSdk 36.
            useLegacyPackaging = true
        }
        resources {
            excludes += "/META-INF/{AL2.0,LGPL2.1}"
        }
    }

    testOptions {
        unitTests.isReturnDefaultValues = true
    }
}

dependencies {
    val composeBom = platform("androidx.compose:compose-bom:2024.10.01")
    implementation(composeBom)

    implementation("androidx.core:core-ktx:1.15.0")
    implementation("androidx.activity:activity-compose:1.9.3")
    implementation("androidx.lifecycle:lifecycle-runtime-ktx:2.8.7")
    implementation("androidx.lifecycle:lifecycle-runtime-compose:2.8.7")
    implementation("androidx.documentfile:documentfile:1.0.1")

    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.ui:ui-graphics")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.compose.material:material-icons-extended")

    implementation("org.jetbrains.kotlinx:kotlinx-coroutines-android:1.9.0")
    implementation("org.apache.commons:commons-compress:1.27.1")

    testImplementation("junit:junit:4.13.2")
    testImplementation("org.json:json:20240303")
}
