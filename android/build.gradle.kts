plugins {
	id("com.android.application")
	id("com.google.protobuf")
}

// Utility function used to get the git version
// All the below replaces the following "gladed.androidgitversion" config:
// configure<com.gladed.androidgitversion.AndroidGitVersionExtension> {
//   codeFormat = "MNNPPBBBB"
//   format = "%tag%%-count%%-branch%%-dirty%"
//   prefix = "v"  // Only tags beginning with v are considered.
//   untrackedIsDirty = false
// }

fun ProviderFactory.git(vararg args: String): String {
	val result = exec {
		commandLine("git", *args)
		isIgnoreExitValue = true
	}
	return result.standardOutput.asText.get().trim()
}

val gitTag = providers.git("describe", "--tags", "--match", "v*", "--abbrev=0")
	.ifEmpty { "v0.0.0" }
val commitsSinceTag = providers.git(
	"rev-list", "$gitTag..HEAD", "--count"
).toIntOrNull() ?: 0
val branchName = providers.git(
	"rev-parse", "--abbrev-ref", "HEAD"
).replace("/", "-")
val isDirty = providers.git("status", "--porcelain")
	.lineSequence()
	.any { it.isNotBlank() && !it.startsWith("??") } // untrackedIsDirty = false

val versionParts = gitTag
	.removePrefix("v")
	.split(".")
	.mapNotNull { it.toIntOrNull() }

// Ensure we have at least 3 components by padding with 0
val major = versionParts.getOrElse(0) { 0 }
val minor = versionParts.getOrElse(1) { 0 }
val patch = versionParts.getOrElse(2) { 0 }

val gitVersionName = if (commitsSinceTag == 0) gitTag else buildString {
	append(gitTag)
	append("-")
	append(commitsSinceTag)
	append("-")
	append(branchName)
	if (isDirty) append("-dirty")
}

val gitVersionCode =
	major * 100_000_000 +
		minor * 1000_000 +
		patch * 10_000 +
		commitsSinceTag

// Independent fork version. Bump the second line for each public revision.
val experimentalVersionLines = file("../EXPERIMENTAL_VERSION.txt").readLines().map { it.trim() }.filter { it.isNotEmpty() }
require(experimentalVersionLines.size == 2)
val experimentalRevision = experimentalVersionLines[0]
require(experimentalRevision.matches(Regex("[0-9]+\\.[0-9]+\\.[0-9]+")))
val experimentalVersionCode = experimentalVersionLines[1].toInt()
require(experimentalVersionCode in 130_000_000..2_100_000_000)
val experimentalSha = providers.git("rev-parse", "HEAD").takeIf { it.matches(Regex("[0-9a-f]{40}")) } ?: "unknown"
val experimentalBranch = branchName.replace(Regex("[^A-Za-z0-9._-]"), "_").ifEmpty { "unknown" }
val experimentalBaseTag = gitTag.replace(Regex("[^A-Za-z0-9._-]"), "_")
val experimentalCiRun = providers.environmentVariable("GITHUB_RUN_ID").orNull?.takeIf { it.matches(Regex("[0-9]+")) } ?: "local"
val experimentalVersionName = "v$experimentalRevision-extend-${experimentalSha.take(12)}" + if (isDirty) "-dirty" else ""

dependencies {
	// appcompat 1.8.0 and later need minSdk 23.
	implementation("androidx.appcompat:appcompat:1.7.1")
	implementation("androidx.documentfile:documentfile:1.1.0")
	// Keep the runtime and protoc versions in step.
	implementation("com.google.protobuf:protobuf-javalite:4.36.2")
	// Leak detection for debug builds, opt-in since its heap dumps freeze the app: ./gradlew -PleakCanary ...
	if (project.hasProperty("leakCanary")) {
		debugImplementation("com.squareup.leakcanary:leakcanary-android:2.14")
	}
}

protobuf {
	protoc {
		artifact = "com.google.protobuf:protoc:4.36.2"
	}

	generateProtoTasks {
		all().forEach { task ->
			task.builtins {
				register("java") {
					option("lite")
				}
			}
		}
	}
}

android {
	flavorDimensions.add("variant")
	namespace = "org.ppsspp.ppsspp"
	signingConfigs {
		getByName("debug") {
			storeFile = file("debug.keystore")
		}
		create("optimized") {
			storeFile = file("debug.keystore")
		}
		if (project.hasProperty("RELEASE_STORE_FILE")) {
			create("release") {
				storeFile = file(project.property("RELEASE_STORE_FILE") as String)
				storePassword = project.property("RELEASE_STORE_PASSWORD") as String
				keyAlias = project.property("RELEASE_KEY_ALIAS") as String
				keyPassword = project.property("RELEASE_KEY_PASSWORD") as String
			}
		}
	}

	compileSdk = 37
	ndkVersion = "29.0.14206865"

	compileOptions {
		sourceCompatibility = JavaVersion.VERSION_17
		targetCompatibility = JavaVersion.VERSION_17
	}

	lint {
		baseline = file("lint-baseline.xml")
	}

	defaultConfig {
		applicationId = "org.ppsspp.ppsspp"
		manifestPlaceholders["achievementsActionPrefix"] = "org.ppsspp.ppsspp"
		// Access the git version info via the extension
		if (gitVersionName != "unknown") {
			println("INFO: Overriding Android Version Name, Code: $gitVersionName $gitVersionCode")
			versionName = gitVersionName
			versionCode = gitVersionCode
		} else {
			println("(not using these:) Android Version Name, Code: $gitVersionName $gitVersionCode")
		}
		file("versionname.txt").writeText(gitVersionName)
		file("versioncode.txt").writeText(gitVersionCode.toString())

		minSdk = 21
		targetSdk = 37
		if (project.hasProperty("ANDROID_VERSION_CODE") && project.hasProperty("ANDROID_VERSION_NAME")) {
			versionCode = (project.property("ANDROID_VERSION_CODE") as String).toInt()
			versionName = project.property("ANDROID_VERSION_NAME") as String
		}
	}
	buildTypes {
		getByName("debug") {
			externalNativeBuild {
				cmake { arguments.add("-DEXPERIMENTAL_BUILD_TYPE=Debug") }
			}
			isDefault = true
			isMinifyEnabled = false
			isJniDebuggable = true
			signingConfig = signingConfigs.getByName("debug")
		}
		create("optimized") {
			isDebuggable = false
			externalNativeBuild {
				cmake { arguments.add("-DEXPERIMENTAL_BUILD_TYPE=Optimized") }
			}
			isMinifyEnabled = false
			isJniDebuggable = true
			signingConfig = signingConfigs.getByName("debug")
		}
		create("optimizedFullAccess") {
			// Same native optimization and signing policy as optimized.
			initWith(getByName("optimized"))
			isDebuggable = false
			externalNativeBuild {
				cmake {
					arguments.removeAll { it.startsWith("-DEXPERIMENTAL_BUILD_TYPE=") }
					arguments.add("-DEXPERIMENTAL_BUILD_TYPE=OptimizedFullAccess")
				}
			}
			matchingFallbacks += listOf("optimized", "release")
		}
		getByName("release") {
			externalNativeBuild {
				cmake { arguments.add("-DEXPERIMENTAL_BUILD_TYPE=Release") }
			}
			isMinifyEnabled = false
			if (project.hasProperty("RELEASE_STORE_FILE")) {
				println("RELEASE_STORE_FILE is set. Using as signing config.")
				signingConfig = signingConfigs.getByName("release")
			} else {
				println("WARNING: RELEASE_STORE_FILE is missing. Release builds will be unusable.")
			}
		}
	}
	externalNativeBuild {
		cmake {
			path = file("../CMakeLists.txt")
		}
	}
	packaging {
		jniLibs.useLegacyPackaging = true
	}
	sourceSets {
		getByName("main") {
			manifest.srcFile("AndroidManifest.xml")
			res.directories.add("res")
			java.directories.add("src")
			aidl.directories.add("src")
			resources.directories.add("src")
			assets.directories.add("../assets")
		}
		create("normal") {
			res.directories.add("normal/res")
		}
		create("gold") {
			res.directories.add("gold/res")
		}
		create("vr") {
			res.directories.add("normal/res")
			manifest.srcFile("VRManifest.xml")
		}
		create("legacy") {
			res.directories.add("legacy/res")
		}
	}
	productFlavors {
		create("normal") {
			isDefault = true
			// Independent Android app, keeping the JNI/Java namespace unchanged.
			applicationId = "org.ppsspp.extend"
			versionName = experimentalVersionName
			versionCode = experimentalVersionCode
			println("INFO: Experimental Normal version: $experimentalVersionName $experimentalVersionCode")
			manifestPlaceholders["achievementsActionPrefix"] = "org.ppsspp.extend"
			dimension = "variant"
			externalNativeBuild {
				cmake {
					arguments.addAll(listOf(
						"-DEXPERIMENTAL_ANDROID_NORMAL=ON",
						"-DEXPERIMENTAL_SOURCE_SHA=$experimentalSha",
						"-DEXPERIMENTAL_SOURCE_BRANCH=$experimentalBranch",
						"-DEXPERIMENTAL_ANDROID_VERSION_NAME=$experimentalVersionName",
						"-DEXPERIMENTAL_ANDROID_VERSION_CODE=$experimentalVersionCode",
						"-DEXPERIMENTAL_BASE_TAG=$experimentalBaseTag",
						"-DEXPERIMENTAL_CI_RUN=$experimentalCiRun",
						"-DEXPERIMENTAL_SOURCE_DIRTY=$isDirty",
						"-DANDROID=true",
						"-DANDROID_PLATFORM=android-21",
						"-DANDROID_TOOLCHAIN=clang",
						"-DANDROID_CPP_FEATURES=",
						"-DANDROID_STL=c++_shared"
					))
				}
			}
			ndk {
				abiFilters.addAll(listOf("armeabi-v7a", "arm64-v8a", "x86_64"))
				// debugSymbolLevel = "FULL"  // These don't actually help much in the Google Play crash report. We do still have symbols locally.
			}
		}
		create("gold") {
			applicationId = "org.ppsspp.ppssppgold"
			dimension = "variant"
			externalNativeBuild {
				cmake {
					arguments.addAll(listOf(
						"-DANDROID=true",
						"-DANDROID_PLATFORM=android-21",
						"-DANDROID_TOOLCHAIN=clang",
						"-DANDROID_CPP_FEATURES=",
						"-DANDROID_STL=c++_shared",
						"-DGOLD=TRUE"
					))
				}
			}
			ndk {
				abiFilters.addAll(listOf("armeabi-v7a", "arm64-v8a", "x86_64"))
				// debugSymbolLevel = "FULL"
			}
		}
		create("legacy") {
			applicationId = "org.ppsspp.ppsspplegacy"
			dimension = "variant"
			targetSdk = 29  // To avoid scoped storage, which is the point of the legacy APK
			externalNativeBuild {
				cmake {
					arguments.addAll(listOf(
						"-DANDROID=true",
						"-DANDROID_PLATFORM=android-21",
						"-DANDROID_TOOLCHAIN=clang",
						"-DANDROID_CPP_FEATURES=",
						"-DANDROID_STL=c++_shared",
						"-DANDROID_LEGACY=TRUE"
					))
				}
			}
			ndk {
				abiFilters.addAll(listOf("armeabi-v7a", "arm64-v8a"))
				// debugSymbolLevel = "FULL"
			}
		}
		create("vr") {
			applicationId = "org.ppsspp.ppssppvr"
			dimension = "variant"
			targetSdk = 29  // To avoid scoped storage, which doesn't work properly on Oculus
			externalNativeBuild {
				cmake {
					arguments.addAll(listOf(
						"-DANDROID=true",
						"-DANDROID_PLATFORM=android-21",
						"-DANDROID_TOOLCHAIN=clang",
						"-DANDROID_CPP_FEATURES=",
						"-DANDROID_STL=c++_shared",
						"-DOPENXR=TRUE",
						"-DANDROID_LEGACY=TRUE"
					))
				}
			}
			ndk {
				abiFilters.addAll(listOf("arm64-v8a"))
			}
		}
	}
	buildFeatures {
		aidl = true
		buildConfig = true
	}
}
androidComponents {
	beforeVariants(selector().all()) { variantBuilder ->
		// **FIXED**: Using simple "setOf"
		val enabledVariants = setOf(
			"normalDebug", "normalOptimized", "normalOptimizedFullAccess", "normalRelease",
			"goldDebug", "goldRelease",
			"vrDebug", "vrOptimized", "vrRelease",
			"legacyDebug", "legacyOptimized", "legacyRelease"
		)
		variantBuilder.enable = variantBuilder.name in enabledVariants
	}
	// Preserve the installed development APK's identity and data.
	onVariants(selector().withFlavor("variant" to "normal")) { variant ->
		val id = when (variant.name) {
			"normalOptimized" -> "org.ppsspp.extend.optimized"
			"normalOptimizedFullAccess" -> "org.ppsspp.extend.fullaccess"
			else -> "org.ppsspp.extend"
		}
		variant.applicationId.set(id)
		variant.manifestPlaceholders.put("achievementsActionPrefix", id)
	}
}

/*
afterEvaluate {
	android.sourceSets.getByName("main").assets.srcDirs.forEach {
		println(it)
	}
}*/

// Use the below to get a lot of deprecation warnings.
// Not really useful to fix most of them though, as the old paths are often needed to support
// old Android versions.
/*
tasks.withType<JavaCompile> {
	options.compilerArgs.addAll(listOf("-Xlint:deprecation"))
}
*/
