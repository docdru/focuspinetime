// Everything that doesn't need Android, so that it runs in plain JVM tests: ./gradlew :core:test
plugins {
    id("org.jetbrains.kotlin.jvm")
    id("org.jetbrains.kotlin.plugin.serialization")
}

java {
    sourceCompatibility = JavaVersion.VERSION_17
    targetCompatibility = JavaVersion.VERSION_17
}
kotlin { compilerOptions { jvmTarget.set(org.jetbrains.kotlin.gradle.dsl.JvmTarget.JVM_17) } }

val protocolDir = projectDir.resolve("../../protocol")

tasks.processResources { from(protocolDir) { include("icons.json") } }
tasks.processTestResources { from(protocolDir) { include("vectors/*") } }

dependencies {
    api("org.jetbrains.kotlinx:kotlinx-serialization-json:1.13.0")
    testImplementation("junit:junit:4.13.2")
}
