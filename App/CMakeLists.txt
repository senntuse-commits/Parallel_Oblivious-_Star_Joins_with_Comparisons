set(APP_NAME app)

find_package(OpenMP REQUIRED)

# App.cpp is the untrusted SGX host driver.  It still links the host-side
# algorithm objects for non-SGX synthetic helpers, but projected JTF-PosjEQ runs go
# through Enclave_u.c and execute inside the enclave.
set(EDL_FILE ${CMAKE_SOURCE_DIR}/Enclave/Enclave.edl)
set(GEN_DIR ${CMAKE_BINARY_DIR}/generated)

file(MAKE_DIRECTORY ${GEN_DIR}/App)

add_custom_command(
  OUTPUT ${GEN_DIR}/App/Enclave_u.c ${GEN_DIR}/App/Enclave_u.h
  COMMAND ${SGX_EDGER8R} --untrusted ${EDL_FILE}
          --search-path ${SGX_COMMON_INC}
          --search-path ${CMAKE_SOURCE_DIR}/Enclave
          --untrusted-dir ${GEN_DIR}/App
  DEPENDS ${EDL_FILE}
  COMMENT "Running sgx_edger8r (untrusted) on ${EDL_FILE}"
)

add_custom_target(Enclave_u_gen
  DEPENDS ${GEN_DIR}/App/Enclave_u.c ${GEN_DIR}/App/Enclave_u.h
)

add_library(Enclave_u_obj OBJECT ${GEN_DIR}/App/Enclave_u.c)
add_dependencies(Enclave_u_obj Enclave_u_gen)
target_include_directories(Enclave_u_obj PRIVATE
  ${GEN_DIR}/App
  ${SGX_COMMON_INC}
)

file(GLOB APP_IMPL_SOURCES CONFIGURE_DEPENDS
  ${CMAKE_SOURCE_DIR}/implement/*.cpp
)

set_source_files_properties(App.cpp PROPERTIES
  OBJECT_DEPENDS ${GEN_DIR}/App/Enclave_u.h
)

add_executable(${APP_NAME} App.cpp ${APP_IMPL_SOURCES} $<TARGET_OBJECTS:Enclave_u_obj>)
target_include_directories(${APP_NAME} PRIVATE
  ${GEN_DIR}/App
  ${SGX_COMMON_INC}
  ${CMAKE_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(${APP_NAME} PRIVATE OpenMP::OpenMP_CXX ${SGX_URTS_LIBRARY})
set_target_properties(${APP_NAME} PROPERTIES
  BUILD_RPATH "${SGX_URTS_LIB_DIR}"
)
add_dependencies(${APP_NAME} Enclave_u_gen Enclave_u_obj enclave_signed)
