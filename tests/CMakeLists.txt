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
)
target_link_libraries(cs_tests PRIVATE cs_plugin_shared Catch2::Catch2WithMain)

include(Catch)
catch_discover_tests(cs_tests)
# I test confrontano valori float esatti di proposito (silenzio, valori dei menu).
set_source_files_properties(CoreParametersTests.cpp ProcessorTests.cpp SynthKnnTests.cpp SynthEngineTests.cpp SynthProcessorTests.cpp SpatialTests.cpp EditorTests.cpp AxisRangeTests.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wno-float-equal>")

# Milestone 2: corpus, segmentazione e descrittori
target_sources(cs_tests PRIVATE AnalysisTests.cpp CorpusTests.cpp)
set_source_files_properties(AnalysisTests.cpp CorpusTests.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wno-float-equal>")

# Milestone 5: Live Audio ed envelope follower
target_sources(cs_tests PRIVATE LiveTests.cpp LiveProcessorTests.cpp)
set_source_files_properties(LiveTests.cpp LiveProcessorTests.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wno-float-equal>")
