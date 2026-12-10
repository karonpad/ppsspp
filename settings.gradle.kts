pluginManagement {
	repositories {
		google()
		mavenCentral()
		gradlePluginPortal()
	}
}
// Use an installed JDK 21 instead of resolving a JDK download plugin.
// CI installs it explicitly; local builds must also have JDK 21.

dependencyResolutionManagement {
	repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
	repositories {
		google()
		mavenCentral()
	}
}

rootProject.name = "PPSSPP"
include(":android")
