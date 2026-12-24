# Extract only the required SDK sources. No dependency subprojects or install steps.
set(IPLUG2_DIR "${CMAKE_BINARY_DIR}/_deps/iplug2")
function(fetch_source path repo revision digest)
  set(archive "${CMAKE_BINARY_DIR}/_deps/${revision}.tar.gz")
  if(EXISTS "${path}/.bv-${revision}")
    return()
  endif()
  file(DOWNLOAD "https://codeload.github.com/${repo}/tar.gz/${revision}"
       "${archive}" EXPECTED_HASH SHA256=${digest} TLS_VERIFY ON)
  file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${archive}.src")
  file(GLOB root "${archive}.src/*")
  # SDK directories in the iPlug archive contain placeholder readmes.
  file(COPY "${root}/" DESTINATION "${path}")
  file(TOUCH "${path}/.bv-${revision}")
endfunction()

fetch_source("${IPLUG2_DIR}" iPlug2/iPlug2 04619fa22e87946e4a01a95dff5b0c7fb4d91f2b
  eeba7c81268fc2a4e7f7715124fae774621a6ba4c50144234c88080b5c48e1c7)
set(sdk "${IPLUG2_DIR}/Dependencies/IPlug")
fetch_source("${sdk}/CLAP_SDK" free-audio/clap e0657772aac32bb40ab383d9bc2e342ee77aab6a
  7e054f79b865752e217165485aa00adfed2b075bb8ec99bac82596d19cf46a3b)
fetch_source("${sdk}/CLAP_HELPERS" free-audio/clap-helpers a380c978f429103e08afc1d17e9efbf3e3c96ee2
  e902dd65e6b3996c656ece9dfb09e57d7cc28b118ba482cbdf61a1dbdf27abbf)
fetch_source("${sdk}/VST3_SDK/base" steinbergmedia/vst3_base fcf9da0bd27a16f7f03773a3a39822f28f5c8477
  3753d45a79b5e324c2843d74a18c8f1117fe0b1118fa9312658aecf6360ec603)
fetch_source("${sdk}/VST3_SDK/pluginterfaces" steinbergmedia/vst3_pluginterfaces 4f547e8e102b47de4a8b8aaf343c73b700786372
  ee70777eebb8450fc04fae2a6dd452f723d12bfb8222af443b8c1f8a9259089a)
fetch_source("${sdk}/VST3_SDK/public.sdk" steinbergmedia/vst3_public_sdk 586dc5e6c8012c3e4b01c79389375cbe96bdb1da
  71319491b771068b8e2c5374c22830a339677e9d54c4cd33af4a0aa210e4c838)
