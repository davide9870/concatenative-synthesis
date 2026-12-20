juce_add_console_app(cs_cli PRODUCT_NAME "cs-cli")
set_target_properties(cs_cli PROPERTIES OUTPUT_NAME "cs-cli")
target_sources(cs_cli PRIVATE main.cpp)
target_link_libraries(cs_cli PRIVATE cs_plugin_shared)
