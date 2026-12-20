cmake_minimum_required(VERSION 3.13)

# As a library in your own project:   add_subdirectory(sc02lib)   then   target_link_libraries(your_app sc02)
# With the Pico SDK: include pico_sdk_import.cmake and pico_sdk_init() before this, as for any library.
# Nothing here needs the heap, an OS, or anything but <math.h>.
if(NOT CMAKE_PROJECT_NAME)
    project(sc02 C)
endif()

add_library(sc02 STATIC src/sc02.c src/sc02_seq.c src/sc02_text.c)
target_include_directories(sc02 PUBLIC include PRIVATE src)
target_compile_features(sc02 PUBLIC c_std_99)

# Build-time choices (see README): SC02_OVERSAMPLE=2 halves the output filter's cost; SC02_SEQ_DEPTH sizes the queue.
set(SC02_OVERSAMPLE 4 CACHE STRING "output oversampling of the host-rate stage (reference: 4)")
set(SC02_SEQ_DEPTH 64 CACHE STRING "rows the sequencer queues (a power of two, at most 128)")
target_compile_definitions(sc02 PUBLIC SC02_OVERSAMPLE=${SC02_OVERSAMPLE} SC02_SEQ_DEPTH=${SC02_SEQ_DEPTH})

# libm: the RP2350 SDK's C library provides it; hosts need -lm.  The per-sample path is single-precision only, so keep
# the default hardware-FPU float build; double math is used once, in sc02_init, to build the coefficient tables.
if(TARGET pico_stdlib)
    target_link_libraries(sc02 PUBLIC pico_stdlib)
else()
    target_link_libraries(sc02 PUBLIC m)
    add_executable(sc02_wav_demo examples/desktop/wav_demo.c)
    target_link_libraries(sc02_wav_demo sc02)
    add_executable(sc02_say_demo examples/desktop/say_demo.c)
    target_link_libraries(sc02_say_demo sc02)
endif()
