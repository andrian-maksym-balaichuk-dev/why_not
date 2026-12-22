include(CMakePackageConfigHelpers)

set(WHYNOT_PACKAGE_CMAKE_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/whynot")

install(TARGETS whynot EXPORT whynotTargets)
install(DIRECTORY "${PROJECT_SOURCE_DIR}/include/whynot" DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/whynot)
install(EXPORT whynotTargets NAMESPACE whynot:: DESTINATION ${WHYNOT_PACKAGE_CMAKE_DIR})

write_basic_package_version_file(
  "${PROJECT_BINARY_DIR}/whynotConfigVersion.cmake"
  COMPATIBILITY SameMajorVersion
  ARCH_INDEPENDENT
)
configure_package_config_file(
  "${PROJECT_SOURCE_DIR}/cmake/whynotConfig.cmake.in" "${PROJECT_BINARY_DIR}/whynotConfig.cmake"
  INSTALL_DESTINATION ${WHYNOT_PACKAGE_CMAKE_DIR}
)
install(
  FILES "${PROJECT_BINARY_DIR}/whynotConfig.cmake" "${PROJECT_BINARY_DIR}/whynotConfigVersion.cmake"
  DESTINATION ${WHYNOT_PACKAGE_CMAKE_DIR}
)
