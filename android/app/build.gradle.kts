plugins { id("com.android.application") }

// Firma y version para poder actualizar la app sin desinstalarla.
// Los datos de firma NO van en git: vienen de variables de entorno (o de gradle.properties local).
val s4KeystorePath: String? = System.getenv("S4_KEYSTORE_PATH")
val s4KeystorePass: String? = System.getenv("S4_KEYSTORE_PASS")
val s4KeyAlias: String? = System.getenv("S4_KEY_ALIAS")
val s4KeyPass: String? = System.getenv("S4_KEY_PASS")
val s4VersionCode: Int = System.getenv("S4_VERSION_CODE")?.toIntOrNull() ?: 1

android {
    namespace = "com.s4ep1.nx"
    compileSdk = 35

    // Nunca cambiar applicationId: es la identidad de la app para Android.
    signingConfigs {
        create("s4release") {
            if (s4KeystorePath != null) {
                storeFile = file(s4KeystorePath)
                storePassword = s4KeystorePass
                keyAlias = s4KeyAlias
                keyPassword = s4KeyPass
            }
        }
    }

    defaultConfig {
        applicationId = "com.s4ep2.nx"
        minSdk = 29
        targetSdk = 35
        // Cada version que se instala encima debe tener un numero MAYOR que la anterior.
        versionCode = s4VersionCode
        versionName = "0.0.1"
        ndk { abiFilters += listOf("arm64-v8a") }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            // Con la firma fija, las actualizaciones conservan los datos. Sin keystore, cae a la de debug.
            if (s4KeystorePath != null) signingConfig = signingConfigs.getByName("s4release")
        }
    }

    // SDL3's Java glue (org.libsdl.app), from the copy in sdk/thirdparty.
    // libSDL3.so, librexruntime.so and libs4ep1.so go into src/main/jniLibs (scripts/android_game_build.sh).
    sourceSets {
        getByName("main") {
            java.srcDirs("src/main/java", "../../sdk/thirdparty/sdl3/android-project/app/src/main/java")
            jniLibs.srcDirs("src/main/jniLibs")
        }
    }

    // Unpacked on install: the runtime finds its own folder, and the GPU plugin beside it, through dladdr.
    // Same setting as the tested ReXGlue Android fork (android/template/app/build.gradle).
    packaging {
        jniLibs { useLegacyPackaging = true }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
