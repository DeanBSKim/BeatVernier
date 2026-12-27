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

function(fetch_vst_interfaces root)
  fetch_source("${root}/pluginterfaces" steinbergmedia/vst3_pluginterfaces 4f547e8e102b47de4a8b8aaf343c73b700786372
  ee70777eebb8450fc04fae2a6dd452f723d12bfb8222af443b8c1f8a9259089a)
endfunction()
