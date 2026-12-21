# Dependency archives are pinned, including the upstream submodule revisions.
# Populate first, then build the original trees as EXCLUDE_FROM_ALL to avoid
# installing development headers, tools, test programs or unused codecs.
set(REV_RTC_ARCHIVES "" CACHE PATH "Optional offline cache of networking source archives")
function(rev_network_sources)
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
  function(rev_archive name upstream sha)
    set(url "https://codeload.github.com/${upstream}")
    if(REV_RTC_ARCHIVES)
      set(url "${REV_RTC_ARCHIVES}/${name}.tar.gz")
    endif()
    FetchContent_Declare(rv_${name} URL "${url}" URL_HASH SHA256=${sha}
      SOURCE_SUBDIR no_auto_build ${ARGN})
    FetchContent_MakeAvailable(rv_${name})
    set(${name}_src "${rv_${name}_SOURCE_DIR}" PARENT_SCOPE)
  endfunction()

  # Mbed TLS 3.6 LTS, libdatachannel 0.25.0 and nlohmann/json 3.12.
  rev_archive(mbedtls Mbed-TLS/mbedtls/tar.gz/82e69999f91126589a28b70dd75b69fbcabe2711
    49562d7a841503708ab8a8d2ef4939e655dfa3d2363ab8400c2f426684f60492)
  rev_archive(framework Mbed-TLS/mbedtls-framework/tar.gz/ced31491c5ec907a6be533512f19dc1779230ac1
    66c5bea27c94cb0e6838c741593e1832497f386b639d64f0a3c3dbf1d71f9055 SOURCE_DIR "${mbedtls_src}/framework")
  set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
  set(ENABLE_PROGRAMS OFF)
  set(ENABLE_TESTING OFF)
  set(MBEDTLS_FATAL_WARNINGS OFF)
  set(DISABLE_PACKAGE_CONFIG_AND_INSTALL ON)
  add_subdirectory("${mbedtls_src}" "${CMAKE_CURRENT_BINARY_DIR}/rtc-tls" EXCLUDE_FROM_ALL)
  # Concurrent TLS signaling and DTLS peers share PSA state. Enable the
  # upstream 3.6 locking implementation for the library and all consumers.
  target_compile_definitions(mbedcrypto PUBLIC MBEDTLS_THREADING_C MBEDTLS_THREADING_PTHREAD)
  target_link_libraries(mbedcrypto PUBLIC Threads::Threads)
  # libdatachannel uses DTLS profile negotiation even in its data-only build.
  target_compile_definitions(mbedtls PUBLIC MBEDTLS_SSL_DTLS_SRTP)
  target_link_libraries(rev_core PRIVATE MbedTLS::mbedcrypto)
  install(FILES "${mbedtls_src}/LICENSE" DESTINATION licenses RENAME mbedtls.txt COMPONENT Player)
  if(NOT REV_NETWORK)
    return()
  endif()
  rev_archive(datachannel paullouisageneau/libdatachannel/tar.gz/7652c88145fa41d23f41acbc8d0ae8916256e34a
    39da48a0d31228fe64a89effdd6751d489bf65b62e29ae0930641ae97fee0646)
  rev_archive(libjuice paullouisageneau/libjuice/tar.gz/9924b454794e00237192c799b7d07d9c7b00af2e
    fae77ffe265e7d0634d70b19fe4d1b19de7268a2f89b48691a49768095f00338 SOURCE_DIR "${datachannel_src}/deps/libjuice")
  rev_archive(usrsctp sctplab/usrsctp/tar.gz/6a768c4618ca2442cfda21064075f84ff94c1863
    ffa7076ee8b93d10a7048af9a45be38bf45f3b05cecfa4334c087120898be1ed SOURCE_DIR "${datachannel_src}/deps/usrsctp")
  rev_archive(plog SergiusTheBest/plog/tar.gz/94899e0b926ac1b0f4750bfbd495167b4a6ae9ef
    92a08bce559b5f28aa88d3fd9071567414b9f43a83fe2a05a6dd14f1da536072 SOURCE_DIR "${datachannel_src}/deps/plog")
  rev_archive(json nlohmann/json/tar.gz/v3.12.0
    4b92eb0c06d10683f7447ce9406cb97cd4b453be18d7279320f7b2f025c10187)

  add_library(MbedTLS::MbedTLS INTERFACE IMPORTED)
  target_link_libraries(MbedTLS::MbedTLS INTERFACE MbedTLS::mbedtls)
  set(NO_TESTS ON)
  set(NO_EXAMPLES ON)
  set(NO_MEDIA ON)
  set(USE_MBEDTLS ON)
  set(sctp_werror OFF)
  add_subdirectory("${datachannel_src}" "${CMAKE_CURRENT_BINARY_DIR}/rtc-stack" EXCLUDE_FROM_ALL)
  add_library(rev_network STATIC src/Room.cpp src/Lan.cpp src/Internet.cpp)
  target_include_directories(rev_network SYSTEM PRIVATE "${json_src}/single_include")
  target_link_libraries(rev_network PUBLIC rev_core PRIVATE LibDataChannel::LibDataChannel MbedTLS::mbedcrypto Threads::Threads)
  if(WIN32)
    target_compile_options(usrsctp PRIVATE -UNOMINMAX)
    target_link_libraries(rev_network PRIVATE ws2_32 iphlpapi crypt32)
  endif()

  function(rev_notice name license)
    install(FILES "${${name}_src}/${license}" DESTINATION licenses RENAME "${name}.txt" COMPONENT Player)
  endfunction()
  rev_notice(datachannel LICENSE)
  rev_notice(libjuice LICENSE)
  rev_notice(usrsctp LICENSE.md)
  rev_notice(plog LICENSE)
  rev_notice(json LICENSE.MIT)
  install(FILES cmake/Network-sources.txt DESTINATION licenses COMPONENT Player)

  if(BUILD_TESTING)
    foreach(t Rooms LanTest)
      add_executable(${t} tests/${t}.cpp)
      target_compile_options(${t} PRIVATE -UNDEBUG)
      target_link_libraries(${t} PRIVATE rev_network)
      add_test(NAME ${t} COMMAND ${t})
      set_tests_properties(${t} PROPERTIES RESOURCE_LOCK port42352 TIMEOUT 35)
    endforeach()
    add_executable(rev_crossplay tests/Crossplay.cpp)
    target_compile_options(rev_crossplay PRIVATE -UNDEBUG)
    target_include_directories(rev_crossplay SYSTEM PRIVATE "${json_src}/single_include")
    target_link_libraries(rev_crossplay PRIVATE rev_network LibDataChannel::LibDataChannel)
    add_test(NAME WebRTC COMMAND rev_crossplay loop)
    add_test(NAME WebRTCMods COMMAND rev_crossplay loop-mods)
    set_tests_properties(WebRTC WebRTCMods PROPERTIES TIMEOUT 45)
  endif()
endfunction()
rev_network_sources()

