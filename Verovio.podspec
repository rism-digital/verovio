Pod::Spec.new do |s|
  s.name           = 'Verovio'
  s.version        = '6.5.0-dev'
  s.license        = { :type => 'LGPL', :file => 'COPYING' }
  s.homepage       = 'https://www.verovio.org/index.xhtml'
  s.authors        = { 'Contributors List' => 'https://github.com/rism-digital/verovio/graphs/contributors' }
  s.summary        = 'Verovio'
  s.source         = { :git => 'https://github.com/rism-digital/verovio.git', :tag => 'version-' + s.version.to_s }
  s.source_files   = 
      'src/**/*.{cpp,cc}',
      'include/{hum,vrv}/*.{h,hpp}',
      'libmei/{dist,addons}/*.{h,cpp}',
      'external/crc/crc.{h,cpp}',
      'external/nlohmann/json.hpp',
      'external/midifile/{include,src}/*.{h,cpp}',
      'external/miniz-cpp/zip_file.hpp',
      'external/pugixml/src/*.{hpp,cpp}',
      'external/tuning-library/include/*.h',
      'external/harfbuzz/src/verovio-harfbuzz.cc',
      'external/harfbuzz/src/*.{h,hh,hpp}',
      'external/woff2/include/woff2/decode.h',
      'external/woff2/src/verovio-woff2.cc',
      'external/woff2/src/{buffer,port,round,store_bytes,table_tags,variable_length,woff2_common}.{h}',
      'external/brotli/c/verovio-brotli.c',
      'external/brotli/c/{include,common,dec}/**/*.h'
  s.public_header_files =
      'include/vrv/*.{h,hpp}',
      'external/nlohmann/json.hpp',
      'external/pugixml/src/*.hpp',
      'libmei/{dist,addons}/*.{h}'
  s.private_header_files = 
      'include/{hum,vrv}/*.{h,hpp}',
      'external/crc/crc.h',
      'external/midifile/include/*.h',
      'external/miniz-cpp/zip_file.hpp',
      'external/pugixml/src/*.hpp',
      'external/tuning-library/include/*.h',
      'libmei/{dist,addons}/*.{h}'
  s.resources      = 'data'
  s.ios.deployment_target = '16.0'
  s.osx.deployment_target = '14.0'
  s.pod_target_xcconfig = {
      "CLANG_CXX_LANGUAGE_STANDARD" => "c++23",
      "CLANG_CXX_LIBRARY" => "libc++",
      "CLANG_WARN_COMMA" => "NO",
      "GCC_C_LANGUAGE_STANDARD" => "gnu11",
      "GCC_DYNAMIC_NO_PIC" => "NO",
      "GCC_NO_COMMON_BLOCKS" => "YES",
      "GCC_SYMBOLS_PRIVATE_EXTERN" => "NO",
      "CLANG_ENABLE_OBJC_ARC" => "YES",
      "CLANG_ENABLE_OBJC_WEAK" => "YES",
      "ENABLE_STRICT_OBJC_MSGSEND" => "YES",
      "MTL_FAST_MATH" => "YES",
      "SUPPORTS_UIKITFORMAC" => "NO",
      "MTL_ENABLE_DEBUG_INFO" => "NO",
      "PRODUCT_BUNDLE_IDENTIFIER" => "digital.rism.VerovioFramework",
      "HEADER_SEARCH_PATHS" => "$(PODS_TARGET_SRCROOT)/external/nlohmann $(PODS_TARGET_SRCROOT)/external/harfbuzz/src $(PODS_TARGET_SRCROOT)/external/woff2/include $(PODS_TARGET_SRCROOT)/external/woff2/src $(PODS_TARGET_SRCROOT)/external/brotli/c/include",
      "GCC_PREPROCESSOR_DEFINITIONS" => "$(inherited) BROTLI_STATIC HB_LEAN HB_MINI HB_OPTIMIZE_SIZE_MORE HB_CONFIG_OVERRIDE_H='\"verovio-hb-config.h\"'"
    }
end
