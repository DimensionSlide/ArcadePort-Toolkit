cmake_minimum_required(VERSION 3.16)
project(ArcadePort VERSION 0.13.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_library(arcadeport_z80
    src/z80/z80_exec.c
    src/z80/z80_decode.c
    src/z80/z80_emit.c
)
target_include_directories(arcadeport_z80 PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_compile_options(arcadeport_z80 PRIVATE -Wall -Wextra)

add_executable(test_z80 tests/test_z80.c)
target_link_libraries(test_z80 PRIVATE arcadeport_z80)
target_compile_options(test_z80 PRIVATE -Wall -Wextra)

# Separate translation of the interpreter with a flat memory array. The
# exerciser is too long to run through a function-pointer bus.
add_executable(test_zex tests/test_zex.c src/z80/z80_exec.c)
target_include_directories(test_zex PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_definitions(test_zex PRIVATE Z80_DIRECT_MEM)
target_compile_options(test_zex PRIVATE -O3 -Wall -Wextra)

add_executable(test_emit tests/test_emit.c)
target_link_libraries(test_emit PRIVATE arcadeport_z80)

add_library(arcadeport_i186
    src/i186/i186_exec.c
    src/i186/i186_decode.c
    src/i186/i186_emit.c
    src/i186/i186_periph.c
    src/i186/leland_sound.c
)
target_include_directories(arcadeport_i186 PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_compile_options(arcadeport_i186 PRIVATE -Wall -Wextra)

add_library(i186_sst SHARED src/i186/i186_exec.c src/i186/i186_flat.c)
target_include_directories(i186_sst PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_compile_options(i186_sst PRIVATE -O3 -Wall -Wextra -fPIC)
set_target_properties(i186_sst PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(test_i186 tests/test_i186.c)
target_link_libraries(test_i186 PRIVATE arcadeport_i186)
target_compile_options(test_i186 PRIVATE -Wall -Wextra)

add_executable(test_i186_emit tests/test_i186_emit.c)
target_link_libraries(test_i186_emit PRIVATE arcadeport_i186)

# Windows (MinGW): link the static zlib (libz.a). Otherwise find_package picks
# libz.dll.a and the exes need zlib1.dll, which Windows does not ship.
if(MINGW)
    set(ZLIB_USE_STATIC_LIBS ON)
endif()
find_package(ZLIB REQUIRED)

add_library(arcadeport_leland
    src/boards/leland.c
    src/boards/leland_snd.c
    src/boards/leland_zip.c
    src/boards/eeprom93.c
    src/boards/ay8910.c
)
target_include_directories(arcadeport_leland PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(arcadeport_leland PUBLIC arcadeport_z80 arcadeport_i186 ZLIB::ZLIB)
target_compile_options(arcadeport_leland PRIVATE -Wall -Wextra)

add_executable(test_leland tests/test_leland.c)
target_link_libraries(test_leland PRIVATE arcadeport_leland)
target_compile_options(test_leland PRIVATE -Wall -Wextra)

option(ARCADEPORT_STATIC_SDL2 "Link SDL2 statically into arcadeport (mingw: needs libSDL2.a)" OFF)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(SDL2 IMPORTED_TARGET sdl2)
endif()
# Namco Pac-Man board (Phase 10): Pac-Man / Puck Man and Ms. Pac-Man families,
# with the 3-voice Namco WSG as its own reusable audio module.
add_library(arcadeport_pacman
    src/boards/pacman.c
    src/audio/namco_wsg.c
)
target_include_directories(arcadeport_pacman PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(arcadeport_pacman PUBLIC arcadeport_z80 ZLIB::ZLIB m)
target_compile_options(arcadeport_pacman PRIVATE -Wall -Wextra)

add_executable(test_pacman tests/test_pacman.c)
target_link_libraries(test_pacman PRIVATE arcadeport_pacman)
target_compile_options(test_pacman PRIVATE -Wall -Wextra)

# Namco Galaga triple-Z80 board (Phase 11): Galaga and Dig Dug, with the same
# Namco WSG module plus behavioural 06XX/51XX/53XX/54XX chips.
add_library(arcadeport_galaga
    src/boards/galaga.c
    src/audio/namco_wsg.c
)
target_include_directories(arcadeport_galaga PUBLIC ${CMAKE_SOURCE_DIR}/include PRIVATE ${CMAKE_SOURCE_DIR}/src/boards)
target_link_libraries(arcadeport_galaga PUBLIC arcadeport_z80 ZLIB::ZLIB m)
target_compile_options(arcadeport_galaga PRIVATE -Wall -Wextra)

add_executable(test_galaga tests/test_galaga.c)
target_link_libraries(test_galaga PRIVATE arcadeport_galaga)
target_compile_options(test_galaga PRIVATE -Wall -Wextra)

# Williams Gen-1 board (Phase 12): Defender, Joust, Robotron: 2084. Original
# MC6809 and MC6800/6808 cores plus the board (PIAs, SC1 blitter, CMOS, DAC).
add_library(arcadeport_williams
    src/boards/williams.c
    src/cpu/m6809.c
    src/cpu/m6800.c
)
target_include_directories(arcadeport_williams PUBLIC ${CMAKE_SOURCE_DIR}/include PRIVATE ${CMAKE_SOURCE_DIR}/src/boards)
target_link_libraries(arcadeport_williams PUBLIC ZLIB::ZLIB m)
target_compile_options(arcadeport_williams PRIVATE -Wall -Wextra)

add_executable(test_m6809 tests/test_m6809.c)
target_link_libraries(test_m6809 PRIVATE arcadeport_williams)
target_compile_options(test_m6809 PRIVATE -Wall -Wextra)

add_executable(test_m6800 tests/test_m6800.c)
target_link_libraries(test_m6800 PRIVATE arcadeport_williams)
target_compile_options(test_m6800 PRIVATE -Wall -Wextra)

add_executable(test_williams tests/test_williams.c)
target_link_libraries(test_williams PRIVATE arcadeport_williams)
target_compile_options(test_williams PRIVATE -Wall -Wextra)

# Atari vector boards (Phase 13): Asteroids, Tempest, Star Wars. Original MOS 6502,
# POKEY, TMS5220, DVG / AVG, math box and vector renderer; the 6809 comes from the Williams library.
add_library(arcadeport_atarivec
    src/boards/atarivec.c
    src/boards/atari_mathbox.c
    src/cpu/m6502.c
    src/audio/pokey.c
    src/audio/tms5220.c
    src/video/avgdvg.c
    src/video/vector.c
)
target_include_directories(arcadeport_atarivec PUBLIC ${CMAKE_SOURCE_DIR}/include PRIVATE ${CMAKE_SOURCE_DIR}/src/boards)
target_link_libraries(arcadeport_atarivec PUBLIC arcadeport_williams ZLIB::ZLIB m)
target_compile_options(arcadeport_atarivec PRIVATE -Wall -Wextra)

# Nintendo Donkey Kong (Phase 15): Z80 + original MCS-48 (8035) sound CPU.
add_library(arcadeport_dkong
    src/boards/dkong.c
    src/cpu/i8048.c
)
target_include_directories(arcadeport_dkong PUBLIC ${CMAKE_SOURCE_DIR}/include PRIVATE ${CMAKE_SOURCE_DIR}/src/boards)
target_link_libraries(arcadeport_dkong PUBLIC arcadeport_z80 ZLIB::ZLIB m)
target_compile_options(arcadeport_dkong PRIVATE -Wall -Wextra)
foreach(t test_i8048 test_dkong)
    add_executable(${t} tests/${t}.c)
    target_link_libraries(${t} PRIVATE arcadeport_dkong)
    target_compile_options(${t} PRIVATE -Wall -Wextra)
endforeach()

# Taito / Midway Space Invaders (Phase 15): original 8080 interpreter + the Space Invaders board.
add_library(arcadeport_invaders
    src/boards/invaders.c
    src/cpu/i8080.c
)
target_include_directories(arcadeport_invaders PUBLIC ${CMAKE_SOURCE_DIR}/include PRIVATE ${CMAKE_SOURCE_DIR}/src/boards)
target_link_libraries(arcadeport_invaders PUBLIC ZLIB::ZLIB m)
target_compile_options(arcadeport_invaders PRIVATE -Wall -Wextra)
foreach(t test_i8080 test_invaders)
    add_executable(${t} tests/${t}.c)
    target_link_libraries(${t} PRIVATE arcadeport_invaders)
    target_compile_options(${t} PRIVATE -Wall -Wextra)
endforeach()

# Konami Frogger (Phase 15): Z80 + Z80 + AY-3-8910 (the AY core lives in arcadeport_leland).
add_library(arcadeport_frogger
    src/boards/frogger.c
)
target_include_directories(arcadeport_frogger PUBLIC ${CMAKE_SOURCE_DIR}/include PRIVATE ${CMAKE_SOURCE_DIR}/src/boards)
target_link_libraries(arcadeport_frogger PUBLIC arcadeport_leland arcadeport_z80 ZLIB::ZLIB m)
target_compile_options(arcadeport_frogger PRIVATE -Wall -Wextra)
add_executable(test_frogger tests/test_frogger.c)
target_link_libraries(test_frogger PRIVATE arcadeport_frogger)
target_compile_options(test_frogger PRIVATE -Wall -Wextra)

# Atari Centipede (Phase 15): reuses the 6502 and POKEY cores of arcadeport_atarivec.
add_library(arcadeport_centiped
    src/boards/centiped.c
)
target_include_directories(arcadeport_centiped PUBLIC ${CMAKE_SOURCE_DIR}/include PRIVATE ${CMAKE_SOURCE_DIR}/src/boards)
target_link_libraries(arcadeport_centiped PUBLIC arcadeport_atarivec ZLIB::ZLIB m)
target_compile_options(arcadeport_centiped PRIVATE -Wall -Wextra)
add_executable(test_centiped tests/test_centiped.c)
target_link_libraries(test_centiped PRIVATE arcadeport_centiped)
target_compile_options(test_centiped PRIVATE -Wall -Wextra)

foreach(t test_m6502 test_pokey test_atarivec)
    add_executable(${t} tests/${t}.c)
    target_link_libraries(${t} PRIVATE arcadeport_atarivec)
    target_compile_options(${t} PRIVATE -Wall -Wextra)
endforeach()

add_library(arcadeport_packcore src/app/packcore.c)
target_link_libraries(arcadeport_packcore PUBLIC arcadeport_leland arcadeport_cps2 arcadeport_dkong arcadeport_invaders arcadeport_frogger arcadeport_centiped arcadeport_midtunit arcadeport_simpsons arcadeport_tmnt arcadeport_model2 arcadeport_pacman arcadeport_galaga arcadeport_williams arcadeport_atarivec)
target_compile_options(arcadeport_packcore PRIVATE -Wall -Wextra)

add_executable(test_packcore tests/test_packcore.c)
target_link_libraries(test_packcore PRIVATE arcadeport_packcore)
target_compile_options(test_packcore PRIVATE -Wall -Wextra)

add_executable(arcadeport-pack src/app/pack.c)
target_link_libraries(arcadeport-pack PRIVATE arcadeport_packcore)
target_compile_options(arcadeport-pack PRIVATE -Wall -Wextra)

if(SDL2_FOUND)
    
add_library(arcadeport_cps2
    src/boards/cps2.c
    src/boards/cps2crypt.c
    src/boards/qsound_hle.c
    src/boards/cps1.c
    src/boards/m68k_bus.c
    src/audio/ym2151.c
    src/audio/okim6295.c
    third_party/musashi/m68kcpu.c
    third_party/musashi/m68kops.c
    third_party/musashi/softfloat/softfloat.c
)
target_include_directories(arcadeport_cps2 PUBLIC ${CMAKE_SOURCE_DIR}/include PRIVATE ${CMAKE_SOURCE_DIR}/src/boards ${CMAKE_SOURCE_DIR}/third_party/musashi ${CMAKE_SOURCE_DIR}/third_party/musashi/softfloat)
target_link_libraries(arcadeport_cps2 PUBLIC arcadeport_leland arcadeport_z80 ZLIB::ZLIB m)
set_source_files_properties(src/boards/cps1.c src/boards/m68k_bus.c src/audio/ym2151.c src/audio/okim6295.c PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")

# Capcom CPS-1 (Phase 14) shares this library: YM2151, OKI MSM6295, CPS-1 board.
foreach(t test_ym2151 test_okim6295 test_cps1)
    add_executable(${t} tests/${t}.c)
    target_link_libraries(${t} PRIVATE arcadeport_cps2)
    target_compile_options(${t} PRIVATE -Wall -Wextra)
endforeach()

add_executable(arcadeport_window src/backend/sdl2/main.c)
    target_link_libraries(arcadeport_window PRIVATE PkgConfig::SDL2)
    target_include_directories(arcadeport_window PRIVATE ${CMAKE_SOURCE_DIR}/include)
    target_compile_options(arcadeport_window PRIVATE -Wall -Wextra)

    add_executable(arcadeport src/app/arcadeport.c src/app/cps2_run.c src/app/cps1_run.c src/app/dkong_run.c src/app/invaders_run.c src/app/frogger_run.c src/app/centiped_run.c src/app/midtunit_run.c src/app/simpsons_run.c src/app/tmnt_run.c src/app/model2_run.c src/app/pacman_run.c src/app/galaga_run.c src/app/williams_run.c src/app/atarivec_run.c src/app/controls_ui.c)
    if(ARCADEPORT_STATIC_SDL2)
        # Fold SDL2 (and libgcc/winpthread) into the exe: no SDL2.dll to ship.
        target_include_directories(arcadeport PRIVATE ${SDL2_STATIC_INCLUDE_DIRS})
        target_compile_options(arcadeport PRIVATE ${SDL2_STATIC_CFLAGS_OTHER})
        target_link_libraries(arcadeport PRIVATE arcadeport_dkong arcadeport_invaders arcadeport_frogger arcadeport_centiped arcadeport_midtunit arcadeport_simpsons arcadeport_tmnt arcadeport_model2 arcadeport_pacman arcadeport_galaga arcadeport_williams arcadeport_atarivec arcadeport_cps2 arcadeport_leland ${SDL2_STATIC_LDFLAGS} -static -s)
    else()
        target_link_libraries(arcadeport PRIVATE arcadeport_dkong arcadeport_invaders arcadeport_frogger arcadeport_centiped arcadeport_midtunit arcadeport_simpsons arcadeport_tmnt arcadeport_model2 arcadeport_pacman arcadeport_galaga arcadeport_williams arcadeport_atarivec arcadeport_cps2 arcadeport_leland PkgConfig::SDL2)
    endif()
    target_compile_options(arcadeport PRIVATE -Wall -Wextra)

    if(WIN32)
        # Windows VERSIONINFO (CompanyName DimensionSlide, version 0.15.0.0)
        # on the runtime. Standalone ports are a copy of this exe with the
        # game image appended, so they carry the same metadata.
        enable_language(RC)
        configure_file(src/runtime/arcadeport.rc.in "${CMAKE_BINARY_DIR}/arcadeport.rc" @ONLY)
        target_sources(arcadeport PRIVATE "${CMAKE_BINARY_DIR}/arcadeport.rc")

        # ArcadePort Builder: the drag-and-drop porting GUI. Since Phase 7b
        # it embeds neither the runtime nor the compatibility table (an
        # unsigned exe carrying another exe tripped antivirus heuristics).
        # It reads arcadeport.exe and compat.zz from its own folder.
        set(AP_BUILDER_MANIFEST "${CMAKE_SOURCE_DIR}/src/gui/builder.manifest")
        configure_file(src/gui/builder.rc.in "${CMAKE_BINARY_DIR}/builder.rc" @ONLY)
        add_executable(ArcadePortBuilder WIN32 src/gui/builder_win32.c "${CMAKE_BINARY_DIR}/builder.rc")
        target_link_libraries(ArcadePortBuilder PRIVATE arcadeport_packcore comctl32 comdlg32 shell32 ole32 -municode -static -s)
        target_compile_options(ArcadePortBuilder PRIVATE -Wall -Wextra -municode)
        set_source_files_properties("${CMAKE_BINARY_DIR}/builder.rc" PROPERTIES
            OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/src/gui/builder.manifest")
        # Put compat.zz next to the two exes in the build folder.
        add_custom_command(TARGET ArcadePortBuilder POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_SOURCE_DIR}/src/gui/compat.zz" "$<TARGET_FILE_DIR:ArcadePortBuilder>/compat.zz"
            COMMENT "Copying compat.zz beside ArcadePortBuilder.exe")
    endif()
endif()


# Analog Devices ADSP-2105 DSP core (Phase 16c, Midway DCS Audio 2K)
add_library(arcadeport_adsp2105
    src/cpu/adsp2105.c
    src/audio/dcs.c
)
target_include_directories(arcadeport_adsp2105 PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_compile_options(arcadeport_adsp2105 PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function -Wno-unused-value)

add_executable(test_adsp2105 tests/test_adsp2105.c)
target_link_libraries(test_adsp2105 PRIVATE arcadeport_adsp2105)
target_compile_options(test_adsp2105 PRIVATE -Wall -Wextra)

# Konami 053248 CPU + GX072 The Simpsons board (Phase 17)
add_library(arcadeport_i960 src/cpu/i960.c)
target_include_directories(arcadeport_i960 PUBLIC include)
if (NOT MSVC)
    target_link_libraries(arcadeport_i960 PUBLIC m)
endif()

add_library(arcadeport_mb86233 src/cpu/mb86233.c)
target_include_directories(arcadeport_mb86233 PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_compile_options(arcadeport_mb86233 PRIVATE -Wall -Wextra -Wno-unused-parameter)
if (NOT MSVC)
    target_link_libraries(arcadeport_mb86233 PUBLIC m)
endif()

add_library(arcadeport_model2 src/boards/model2.c
    src/boards/model2_3d.c
    src/audio/multipcm.c)
target_include_directories(arcadeport_model2 PUBLIC ${CMAKE_SOURCE_DIR}/include PRIVATE ${CMAKE_SOURCE_DIR}/src/boards ${CMAKE_SOURCE_DIR}/third_party/musashi)
target_link_libraries(arcadeport_model2 PUBLIC arcadeport_i960 arcadeport_mb86233 arcadeport_cps2 ZLIB::ZLIB m)
target_compile_options(arcadeport_model2 PRIVATE -Wall -Wextra -Wno-unused-parameter)

add_library(arcadeport_konami_cpu
    src/cpu/konami_cpu.c
)
target_include_directories(arcadeport_konami_cpu PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_compile_options(arcadeport_konami_cpu PRIVATE -Wall -Wextra)

add_executable(test_konami_cpu tests/test_konami_cpu.c)
target_link_libraries(test_konami_cpu PRIVATE arcadeport_konami_cpu)
target_compile_options(test_konami_cpu PRIVATE -Wall -Wextra)

add_library(arcadeport_simpsons
    src/boards/simpsons.c
    src/audio/k053260.c
)
target_include_directories(arcadeport_simpsons PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(arcadeport_simpsons PUBLIC arcadeport_konami_cpu arcadeport_z80 arcadeport_cps2 ZLIB::ZLIB m)
target_compile_options(arcadeport_simpsons PRIVATE -Wall -Wextra)

add_library(arcadeport_tmnt
    src/boards/tmnt.c
)
target_include_directories(arcadeport_tmnt PUBLIC ${CMAKE_SOURCE_DIR}/include PRIVATE ${CMAKE_SOURCE_DIR}/src/boards ${CMAKE_SOURCE_DIR}/third_party/musashi)
target_link_libraries(arcadeport_tmnt PUBLIC arcadeport_z80 arcadeport_cps2 ZLIB::ZLIB m)
target_compile_options(arcadeport_tmnt PRIVATE -Wall -Wextra)

add_executable(test_tmnt tests/test_tmnt.c)
target_link_libraries(test_tmnt PRIVATE arcadeport_tmnt)
target_compile_options(test_tmnt PRIVATE -Wall -Wextra)

add_executable(test_simpsons tests/test_simpsons.c)
target_link_libraries(test_simpsons PRIVATE arcadeport_simpsons)
target_compile_options(test_simpsons PRIVATE -Wall -Wextra)

# Texas Instruments TMS34010 CPU core (Phase 16, Midway T-Unit)
add_library(arcadeport_tms34010
    src/cpu/tms34010/tms34010.c
)
target_include_directories(arcadeport_tms34010 PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_compile_options(arcadeport_tms34010 PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-type-limits -Wno-sign-compare -Wno-unused-function)

add_executable(test_tms34010 tests/test_tms34010.c)
target_link_libraries(test_tms34010 PRIVATE arcadeport_tms34010)
target_compile_options(test_tms34010 PRIVATE -Wall -Wextra)


# Midway T-Unit board (Phase 16): Mortal Kombat (mk, mkr4); shared foundation for MK2 & NBA Jam
add_library(arcadeport_midtunit
    src/boards/midtunit.c
    src/cpu/m6809.c
    src/audio/ym2151.c
    src/audio/okim6295.c
)
target_include_directories(arcadeport_midtunit PUBLIC ${CMAKE_SOURCE_DIR}/include PRIVATE ${CMAKE_SOURCE_DIR}/src/boards)
target_link_libraries(arcadeport_midtunit PUBLIC arcadeport_tms34010 arcadeport_adsp2105 ZLIB::ZLIB m)
target_compile_options(arcadeport_midtunit PRIVATE -Wall -Wextra)

add_executable(test_midtunit tests/test_midtunit.c)
target_link_libraries(test_midtunit PRIVATE arcadeport_midtunit)
target_compile_options(test_midtunit PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME z80_unit COMMAND test_z80)
add_test(NAME i186_unit COMMAND test_i186)
add_test(NAME leland_board COMMAND test_leland)
add_test(NAME packcore COMMAND test_packcore)
add_test(NAME pacman_board COMMAND test_pacman)
add_test(NAME galaga_board COMMAND test_galaga)
add_test(NAME m6809_unit COMMAND test_m6809)
add_test(NAME m6800_unit COMMAND test_m6800)
add_test(NAME williams_board COMMAND test_williams)
add_test(NAME m6502_unit COMMAND test_m6502)
add_test(NAME pokey_unit COMMAND test_pokey)
add_test(NAME atarivec_board COMMAND test_atarivec)
add_test(NAME i8048_unit COMMAND test_i8048)
add_test(NAME dkong_board COMMAND test_dkong)
add_test(NAME i8080_unit COMMAND test_i8080)
add_test(NAME invaders_board COMMAND test_invaders)
add_test(NAME frogger_board COMMAND test_frogger)
add_test(NAME centiped_board COMMAND test_centiped)
add_test(NAME tms34010_unit COMMAND test_tms34010)
add_test(NAME adsp2105_unit COMMAND test_adsp2105)
add_test(NAME midtunit_board COMMAND test_midtunit)
add_test(NAME konami_cpu_unit COMMAND test_konami_cpu)

add_executable(test_i960 tests/test_i960.c)
target_link_libraries(test_i960 PRIVATE arcadeport_i960)
add_test(NAME i960_unit COMMAND test_i960)

add_executable(test_mb86233 tests/test_mb86233.c)
target_link_libraries(test_mb86233 PRIVATE arcadeport_mb86233)
add_test(NAME mb86233_unit COMMAND test_mb86233)

add_executable(test_model2 tests/test_model2.c)
target_link_libraries(test_model2 PRIVATE arcadeport_model2)
add_test(NAME model2_board COMMAND test_model2)

add_executable(test_multipcm tests/test_multipcm.c src/audio/multipcm.c)
target_include_directories(test_multipcm PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_multipcm PRIVATE m)
add_test(NAME multipcm_unit COMMAND test_multipcm)
add_test(NAME simpsons_board COMMAND test_simpsons)
add_test(NAME tmnt_board COMMAND test_tmnt)
if(SDL2_FOUND)
    add_test(NAME arcadeport_demo COMMAND arcadeport --demo)
    add_test(NAME ym2151_unit COMMAND test_ym2151)
    add_test(NAME okim6295_unit COMMAND test_okim6295)
    add_test(NAME cps1_board COMMAND test_cps1)
endif()
add_test(NAME i186_emit COMMAND ${CMAKE_COMMAND}
    -DGEN=$<TARGET_FILE:test_i186_emit>
    -DCC=${CMAKE_C_COMPILER}
    -DINC=${CMAKE_SOURCE_DIR}/include
    -DSRC=${CMAKE_SOURCE_DIR}/src/i186/i186_exec.c
    -DEMIT=${CMAKE_SOURCE_DIR}/src/i186/i186_emit.c
    -DDECODE=${CMAKE_SOURCE_DIR}/src/i186/i186_decode.c
    -DHARNESS=${CMAKE_SOURCE_DIR}/tests/i186_emit_main.c
    -DOUT=${CMAKE_BINARY_DIR}/i186-emit
    -P ${CMAKE_SOURCE_DIR}/tests/run_i186_emit.cmake)
add_test(NAME analyze_fixture COMMAND ${CMAKE_COMMAND} -E env PYTHONPATH=${CMAKE_SOURCE_DIR}/tools
         python3 ${CMAKE_SOURCE_DIR}/tests/test_analyze.py)
add_test(NAME emit COMMAND ${CMAKE_COMMAND}
    -DGEN=$<TARGET_FILE:test_emit>
    -DCC=${CMAKE_C_COMPILER}
    -DINC=${CMAKE_SOURCE_DIR}/include
    -DSRC=${CMAKE_SOURCE_DIR}/src/z80/z80_exec.c
    -DHARNESS=${CMAKE_SOURCE_DIR}/tests/emit_main.c
    -P ${CMAKE_SOURCE_DIR}/tests/run_emit.cmake)
add_test(NAME zexdoc COMMAND test_zex ${CMAKE_SOURCE_DIR}/third_party/zexall/zexdoc.com 25000000000)
add_test(NAME zexall COMMAND test_zex ${CMAKE_SOURCE_DIR}/third_party/zexall/zexall.com 25000000000)
set_tests_properties(zexdoc zexall PROPERTIES TIMEOUT 900)

if(WIN32 AND SDL2_FOUND)
    target_link_libraries(arcadeport PRIVATE comctl32)
endif()
