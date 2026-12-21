juce_add_console_app(cs_tests PRODUCT_NAME "cs_tests")
target_sources(cs_tests PRIVATE
    AllocationCounter.cpp
    CoreParametersTests.cpp
    ProcessorTests.cpp
    SynthKnnTests.cpp
    SynthEngineTests.cpp
    SynthProcessorTests.cpp
    SpatialTests.cpp
    EditorTests.cpp
    AxisRangeTests.cpp
    LockCounter.cpp
    StressTests.cpp
)
target_link_libraries(cs_tests PRIVATE cs_plugin_shared Catch2::Catch2WithMain ${CMAKE_DL_LIBS})
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # LockCounter: l'eseguibile esporta pthread_mutex_lock & co., così anche le chiamate da libstdc++ passano di lì.
    set_target_properties(cs_tests PROPERTIES ENABLE_EXPORTS ON)
endif()

include(Catch)
catch_discover_tests(cs_tests)
# I test confrontano valori float esatti di proposito (silenzio, valori dei menu).
set_source_files_properties(CoreParametersTests.cpp ProcessorTests.cpp SynthKnnTests.cpp SynthEngineTests.cpp SynthProcessorTests.cpp SpatialTests.cpp EditorTests.cpp AxisRangeTests.cpp StressTests.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wno-float-equal>")

# Milestone 2: corpus, segmentazione e descrittori
target_sources(cs_tests PRIVATE AnalysisTests.cpp CorpusTests.cpp)
set_source_files_properties(AnalysisTests.cpp CorpusTests.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wno-float-equal>")

# Milestone 5: Live Audio ed envelope follower
target_sources(cs_tests PRIVATE LiveTests.cpp LiveProcessorTests.cpp)
set_source_files_properties(LiveTests.cpp LiveProcessorTests.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wno-float-equal>")

# Milestone 7 (parte 2): viste Analyze ed Edit, modifica dei grani, ascolto
target_sources(cs_tests PRIVATE CorpusViewTests.cpp)
set_source_files_properties(CorpusViewTests.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wno-float-equal>")
