# OptLevi reference recovery — Osmium 1.0

Audit date: 2026-12-03. Research only; no new runtime hooks, no code copied from OptLevi or Sodium. The original Minecraft binary and reference archives stay outside the public repository.

## Recovered inputs

- Owner-uploaded libminecraftpe.zip (104111279 bytes): contains libminecraftpe.so (350684081 bytes).
- project.zip: project/latest.log, project/previous.log, screenshots and nested referência.zip (LL-ModMenu source).
- OptLevi-0.15.2-JSE-Alpha3.zip: contains OptLevi-0.15.2-JSE-alpha3-arm64-v8a.levipack (compiled package, not the latest source tree).
- gold_mine v2.zip: 14 compiled materials including RenderChunk, Newb material sources, NMDK-build-19, GodRays 1.0.4, Immersive Storms, DynamicThirdPerson, DiagonalConnections, LL-ModMenu, Do-A-Barrel-Roll and LeviMegaBeaconBeams.
- OptLevi GitHub feature/java-composite-pipeline-v13, commit c4758f0d0483b8745c712d649262d5ba2677f4ac: native-template/android/CMakeLists.txt, ModMenuMod.cpp, Entry.cpp, EglOverlay.cpp, TouchInput.cpp, platform/Jni.cpp and src/android/ShaderLogExport.cpp. This older branch is not assumed identical to the Alpha 3 binary.

## Exact game binary identity (readelf and SHA-256)

- ELF64, AArch64, little endian, ET_DYN, SONAME libminecraftpe.so.
- GNU Build ID: eb291b883dfdfaff70c4999c2eabd61885ae3e15
- SHA-256: 243aee08f12df5f411cb223dd84e8005e23583a110c7320d8287330cdfaca7dc
- Android note: API 26, NDK r28c (13676358).
- Imported public GLES/EGL functions observed: eglSwapBuffers, glDrawArrays, glDrawElements, glBindBuffer, glBufferData, glBufferSubData, glUseProgram, glBindTexture.
- Dependencies include libEGL.so, libGLESv2.so and libc++_shared.so. It also depends on libmtbinloader2.so: record the fact only; do not analyze or integrate that loader.
- Exact Minecraft marketing/version number is not established from the ELF header. Gold Mine GodRays README identifies its own 1.26.66.1 reference ELF as e96ddd68541814923c35460f8b99f27a66c51232, which is DIFFERENT. Do not reuse any address, signature or C++ layout from that build without independent validation.

## OptLevi successful path: observed evidence vs source

The supplied project/latest.log contains automatic Android media log initialization, an installed ClientUpdate observer, camera correlation with native subchunks, deferred draw counters, submitted effects and execution of OptLevi-Import-Probe.zip final pass. project/previous.log records Android picker return and BSL archive import but also rejected draws and missing material data. These are runtime reports, not proof of full BSL compatibility, every menu action, or FPS gains.

The actual Alpha 3 package has:
- type preload-native; entry libOptLevi.so; minecraft_versions ["1.26.*"]; overwrite_folders resources/minecraft_resource_packs; icon.png.
- DT_NEEDED libpreloader.so and libc++_shared.so; PLGetModRegistration exported; pl::input::registerTouchCallback and pl::modmenu::registerModule/registerButton imported as strong undefined symbols.
- Resources under OptLevi/resources/minecraft_resource_packs/LeviAPI. The shipped start_screen.json and pause_screen.json contain only their namespaces; their manifest describes launcher SDK controls for clicks. Do not treat the older JSON button prototype as the active Alpha 3 implementation.

Older Android template source shows a lifecycle registration, explicit link to preloader, EGL overlay, touch callbacks, actual launcher ModMenu registration, JNI class loader and external-media discovery with retries. Use those public interface contracts as references, not source transplantation.

LL-ModMenu in project.zip is a Windows x64 LeviLamina 26.51.7 DLL/MossUI project. It registers a resource pack and a real screen-controller handler for the Mods button. It is useful for design/architecture, not an Android drop-in. NMDK explicitly calls itself closed source; do not adopt without separate license and ABI review.

## Implications for Osmium

The current menu candidate (8363ed5) uses SDK header-only lifecycle and weak optional runtime imports rather than the strong preloader dependency observed in Alpha 3. This is a credible compatibility hypothesis, not a diagnosed cause of the missing folder: device launcher logs are still needed. Preserve the independent core, exact filename osmium_mod.so and version 1.0.

Next integration gate:
1. Identify launcher runtime revision and obtain the matching ARM64 libpreloader.so and libc++_shared.so for local link/ABI verification; do not redistribute these binaries. Match the actual launcher STL/SDK ABI and confirm DT_NEEDED and exported lifecycle entry, retaining no-undefined linking for required imports.
2. Reproduce loader-compatible manifest/package and verify load/enable log before rendering. Preserve the requested osmium_mod.so name; confirm launcher accepts this name on device.
3. Retry media-path discovery after the application/activity is ready, rotate latest/previous logs, verify config persistence and report the actual writable path.
4. Use the launcher-provided callback for a real button and a GLES panel, avoid guessed screen tap positions. Verify DPI, context recreation, touch ownership, close/reopen and coexistence with OptLevi.
5. Use ELF Build ID gates before game-specific hooks. Observe actual game rendering before enabling any optimization. Public GL imports alone do not establish native mesh layout.

No Minecraft ELF, compiled OptLevi package, reference source archive or third-party runtime is committed. No new build or release is implied by this research document.
