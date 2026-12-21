add_library(secc_nginx MODULE NginxPlugin.cpp secc_nginx.conf)

target_include_directories(secc_nginx PRIVATE "${PROJECT_SOURCE_DIR}")
target_link_libraries(secc_nginx PRIVATE Qt6::Core)

set_target_properties(secc_nginx PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/secc-parsers"
)

install(TARGETS secc_nginx
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/secc/parsers"
)
