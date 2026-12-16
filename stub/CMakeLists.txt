add_library(ModUpdaterStub SHARED src/stub.cpp ${PROJECT_SOURCE_DIR}/proxy/dsound_forward.cpp ${PROJECT_SOURCE_DIR}/proxy/dsound.def)
set_target_properties(ModUpdaterStub PROPERTIES OUTPUT_NAME dsound)
target_link_libraries(ModUpdaterStub PRIVATE mu_agent_core)
