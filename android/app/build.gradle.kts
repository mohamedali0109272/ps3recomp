plugins {
    id("com.android.application")
}

android {
    namespace = "dev.ps3recomp.android"
    compileSdk = 34

    defaultConfig {
        applicationId = "dev.ps3recomp.android"
        minSdk = 26
        targetSdk = 34
        versionCode = 1
        versionName = "0.1.0"

        ndk {
            abiFilters += listOf("arm64-v8a")
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }
}
