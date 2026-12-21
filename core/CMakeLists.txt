# Libreria core: nessuna dipendenza da JUCE né dalla GUI.
add_library(cs_core STATIC
    src/Parameters.cpp
    src/SpeakerLayouts.cpp
    src/analysis/Fft.cpp
    src/analysis/Resampler.cpp
    src/analysis/Descriptors.cpp
    src/analysis/Segmentation.cpp
    src/analysis/UnitDescriptors.cpp
    src/corpus/Json.cpp
    src/corpus/Corpus.cpp
    src/corpus/ToGrainCorpus.cpp
    src/live/LiveInput.cpp
    src/live/LiveAnalyzer.cpp
    src/live/EnvelopeFollower.cpp
)
target_include_directories(cs_core PUBLIC include)
target_compile_features(cs_core PUBLIC cxx_std_20)
set_target_properties(cs_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(cs_core PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic>)

# Milestone 4: motore dei grani (kNN, trigger, inviluppi, filtro, transp, gain)
target_sources(cs_core PRIVATE
    src/synth/Knn.cpp
    src/synth/SynthParams.cpp
    src/synth/GrainEngine.cpp
    src/synth/MonitorPlayer.cpp
)

# Milestone 6: uscita multicanale (VBAP 2D con spread omni), variazioni a VarRate, Scatter, meter
target_sources(cs_core PRIVATE
    src/spatial/Vbap2D.cpp
    src/spatial/OutputParams.cpp
    src/spatial/PanModulator.cpp
    src/spatial/Spatializer.cpp
)
