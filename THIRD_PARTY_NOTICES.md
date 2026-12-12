# Third-Party Notices

This file is the source-tree notice inventory for the current Cuexis Stage 3 tree. Versions below are resolved by the pinned vcpkg baseline `40f3c709db80acf154ac4b17a1f83c564ebd022e`. Exact distributed transitive notices must be verified again before each release. The base Playback SDK package does not distribute SDL3, glad, or the in-tree OpenGL adapter; only an install that explicitly includes the optional AudioSDL component adds the SDL3 notice.

## Direct Dependencies

| Dependency | Version | Upstream | Purpose / owner | License | Player distribution | Alternative / exit path |
| --- | --- | --- | --- | --- | --- | --- |
| SDL3 | 3.4.12 | https://github.com/libsdl-org/SDL | Window/lifecycle/OpenGL platform integration and optional default-route audio transport / `cuexis_platform_sdl`, `cuexis_render_opengl`, `cuexis_audio_sdl`; the build-tree-only `cuexis_platform_sdl_tests` and `cuexis_player_control_tests` targets also link SDL3 for real key-event injection and the production Player-surface test wiring, and are not distributed | zlib; some configurations also contain MIT or Apache-2.0 code | Shared runtime library for Player or an AudioSDL consumer; the test targets are build-tree only and enter no package | Replace behind the platform, render and audio adapter modules |
| EnTT | 3.16.0 | https://github.com/skypjack/entt | Runtime ECS registry / `cuexis_world` | MIT | Header code is compiled into engine binaries | Replace only through the World boundary; a custom ECS is not planned |
| GLM | 1.0.3 | https://github.com/g-truc/glm | Private vector, quaternion and matrix calculations behind Cuexis-owned math types / `cuexis_core`, Chart import and Runtime transforms | MIT | Header code is compiled into engine binaries | Replace behind Cuexis math conversion and transform functions |
| spdlog | 1.17.0#1 | https://github.com/gabime/spdlog | Player-private structured logging / `cuexis_player` | MIT | Linked only into the optional Player | Replace inside the Player application; Playback receives instance-owned host sinks |
| fmt | 12.2.0#1 | https://github.com/fmtlib/fmt | Transitive formatting dependency of spdlog | MIT | Linked only when the selected spdlog package requires it | Follows the Player-private spdlog dependency |
| glad | 0.1.36 | https://github.com/Dav1dde/glad | OpenGL function loader / `cuexis_render_opengl` | MIT; generated Khronos specification content is Apache-2.0 and other registry licenses | Linked into the OpenGL backend | Replace inside `cuexis_render_opengl` with another maintained loader |
| nlohmann-json | 3.12.0#2 | https://github.com/nlohmann/json | Internal JSON DOM and parsing / `cuexis_json_support` | MIT | Header code is compiled into engine binaries | Replace inside the JSON support boundary; public APIs expose only Cuexis types |
| JSON Schema Validator | 2.4.0 | https://github.com/pboettch/json-schema-validator | Structural validation of versioned JSON documents / `cuexis_json_support` | MIT | Linked runtime code | Replace behind the JSON support validation adapter |
| minizip-ng | 4.1.0 | https://github.com/zlib-ng/minizip-ng | Private ZIP Stored reader/writer behind the internal `cuexis_cxc` target; all optional compression and encryption features disabled | zlib | Linked only through CXC-capable internal/package paths; never exposed in public headers | Replace behind `cuexis_cxc` with another mature ZIP implementation while retaining Cuexis envelope validation |
| Catch2 | 3.15.2#1 | https://github.com/catchorg/Catch2 | Unit tests / test targets only | BSL-1.0 | Not linked into Player | Re-evaluate only through an ADR if Catch2 and small Fakes become insufficient |
| tl-expected | 1.3.1 | https://github.com/TartanLlama/expected | C++20 `cuexis::core::Result` foundation / `cuexis_core` | CC0-1.0 | Header code is compiled into engine binaries | Replace with `std::expected` after a future C++ standard migration |
| shaderc | 2026.2 | https://github.com/google/shaderc | Optional GLSL 450 to SPIR-V compile facade / internal `cuexis_shader` only when feature `shader-tools` is enabled | Apache-2.0 | Not linked into Playback, Player, or the base SDK package | Replace behind `cuexis_shader`; never link from `cuexis_playback` |
| SPIRV-Tools | 1.4.350.1 | https://github.com/KhronosGroup/SPIRV-Tools | Optional SPIR-V validation / internal `cuexis_shader` only when feature `shader-tools` is enabled | Apache-2.0 | Not linked into Playback, Player, or the base SDK package | Replace behind `cuexis_shader` |
| SPIRV-Cross | 1.4.350.1 | https://github.com/KhronosGroup/SPIRV-Cross | Optional SPIR-V reflection and GLSL 330 / ES 300 lowering / internal `cuexis_shader` only when feature `shader-tools` is enabled | Apache-2.0 | Not linked into Playback, Player, or the base SDK package | Replace behind `cuexis_shader` |
| libpng | 1.6.58 | https://github.com/pnggroup/libpng | Optional PNG decode / internal `cuexis_media_import` only when feature `media-tools` is enabled | libpng-2.0 | Not linked into Playback, Player, or the base SDK package | Replace behind `cuexis_media_import`; a profile change requires owner re-ruling |
| libjpeg-turbo | 3.2.0 | https://github.com/libjpeg-turbo/libjpeg-turbo | Optional JPEG decode / internal `cuexis_media_import` only when feature `media-tools` is enabled | BSD-3-Clause and IJG; the distribution also carries zlib and BSD-3-Clause-No-Nuclear-Warranty components | Not linked into Playback, Player, or the base SDK package | Replace behind `cuexis_media_import`; a profile change requires owner re-ruling |
| minimp3 | 2021-11-30 | https://github.com/lieff/minimp3 | Optional MPEG Layer III decode / internal `cuexis_media_import` only when feature `media-tools` is enabled | CC0-1.0 | Not linked into Playback, Player, or the base SDK package | Replace behind `cuexis_media_import`; a profile change requires owner re-ruling |
| libvorbis | 1.3.7#4 | https://github.com/xiph/vorbis | Optional Ogg Vorbis decode / internal `cuexis_media_import` only when feature `media-tools` is enabled | BSD-3-Clause | Not linked into Playback, Player, or the base SDK package | Replace behind `cuexis_media_import`; a profile change requires owner re-ruling |
| libogg | 1.3.6#1 | https://github.com/xiph/ogg | Ogg container framing for the Vorbis adapter / internal `cuexis_media_import` only when feature `media-tools` is enabled | BSD-3-Clause | Not linked into Playback, Player, or the base SDK package | Replace behind `cuexis_media_import` |
| libFLAC | 1.5.0 | https://github.com/xiph/flac | Optional native FLAC decode / internal `cuexis_media_import` only when feature `media-tools` is enabled | BSD-3-Clause | Not linked into Playback, Player, or the base SDK package | Replace behind `cuexis_media_import`; a profile change requires owner re-ruling |
| zlib | 1.3.2#1 | https://github.com/madler/zlib | Transitive decompression dependency of the optional libpng port | Zlib | Not linked into Playback, Player, or the base SDK package | Follows the libpng dependency |

## Vendored Hash Implementations

| Component | Fixed upstream revision | License | Distribution and boundary |
| --- | --- | --- | --- |
| SHA-Intrinsics (Jeffrey Walton; based on Intel and Sean Gulley / miTLS) | `https://github.com/noloader/SHA-Intrinsics` @ `d03795497f3e4576083fc2cd8fe0b924f24d0bb2` | Public-domain declaration retained in source | x86 SHA-256 compression compiled privately into Core; runtime CPU checks and portable fallback; `third_party/sha_intrinsics/LICENSE` installed as `sha-intrinsics-copyright` |
| FNV (Landon Curt Noll, Fowler/Noll/Vo) | `https://github.com/lcn2/fnv` @ `4001d0d4f6d81b29a02bda592c7712c68434525a` | Unlicense / public domain, full declaration retained | Adapted FNV-1a 64-bit buffer loop compiled into recovery; constants and byte order unchanged; `third_party/fnv/LICENSE` installed as `fnv-copyright` |

Original source hashes and Cuexis adaptation notes are recorded in each vendored directory's
`upstream.json`. No new runtime DLL, vcpkg port, or upstream baseline change is introduced.

## Generated Registry Inputs

The glad package is generated from Khronos OpenGL/EGL registry inputs. The installed registry files carry per-file MIT, Apache-2.0 or Khronos notices. Packaging must preserve the notices required by the generated glad sources.

The static base Playback/Content/Audio install copies the exact vcpkg copyright files for EnTT,
GLM, JSON Schema Validator, nlohmann-json and tl-expected into `share/Cuexis/licenses`. A static
install that includes the internal CXC implementation must additionally copy the minizip-ng copyright. An install
that includes the optional AudioSDL component additionally copies the SDL3 copyright. This
inventory does not replace those full texts. Player packaging must additionally preserve the
SDL3, glad, spdlog and applicable fmt notices required by the artifacts it redistributes.

The runnable Player distribution produced by the `cuexis_player_dist` target ships the project
`LICENSE`, `NOTICE` and `THIRD_PARTY_NOTICES.md` plus `licenses/` with the exact vcpkg copyright
texts for entt, fmt, glad, glm, json-schema-validator, minizip-ng, nlohmann-json, sdl3, spdlog and
tl-expected. That set is the Player link closure: the static SDK implementation targets compiled
into the Player plus the third-party runtime libraries the packaged executable loads. The vcpkg
port that builds `nlohmann_json_schema_validator.dll` ships no `copyright` file, so its upstream
JSON Schema Validator text is registered once as `json-schema-validator-copyright.txt`. A MinGW
distribution additionally carries the compiler runtime (`libgcc_s_seh-1.dll`, `libstdc++-6.dll`,
`libwinpthread-1.dll`); toolchain runtimes are not third-party project dependencies and are not
listed in `licenses/`. The `cuexis_player_distribution` gate checks this set for exact equality in
both directions.

Optional vcpkg feature `shader-tools` additionally resolves shaderc 2026.2, SPIRV-Tools
1.4.350.1 and SPIRV-Cross 1.4.350.1, plus transitive glslang 16.4.0 (BSD-3-Clause with Apache-2.0
Google components) and SPIRV-Headers. Those ports are developer-only compile-time tools for
`cuexis_shader` / `cuexis_asset_importer`. They are not part of the installed Playback package,
are not copied into `share/Cuexis/licenses`, and must not appear in `CuexisConfig.cmake`.

Optional vcpkg feature `media-tools` additionally resolves libpng 1.6.58, libjpeg-turbo 3.2.0,
minimp3 2021-11-30, libvorbis 1.3.7#4, libogg 1.3.6#1, libFLAC 1.5.0 and transitive zlib 1.3.2#1
for the developer-only offline `cuexis_media_import` / `cuexis_media_importer` tools. Those ports
are not part of the installed Playback package, are not copied into `share/Cuexis/licenses`, and must
not appear in `CuexisConfig.cmake`. A release that distributes an importer artifact must preserve the
libpng, libjpeg-turbo, minimp3, libvorbis, libogg, libFLAC and zlib notices from the vcpkg
`copyright` files for the exact resolved versions.

libvorbis is built from the repository overlay port `vcpkg-overlays/libvorbis`, which adds
`0005-unify-m-pi-precision.patch` on top of the registry revision. The patch changes only the
fallback `M_PI` constant in `lib/os.h`; it does not alter licensing, so the BSD-3-Clause notice and
the vcpkg `copyright` file above remain the complete obligation.
