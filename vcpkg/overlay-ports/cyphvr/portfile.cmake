vcpkg_from_github(
	OUT_SOURCE_PATH SOURCE_PATH
	REPO Cyphall/CyphVR
	REF "399de911132d33a18ffb509dbbf6be2345d0c4e0e8113878b14c1f94d23140ab"
	SHA512 a41fa0da6e893cfab8f8dc98e23af312a43e85770407999d6801f6512ed294a20d3ad24a2e9f4881c1826ce2eac2a5664b8841bf5671c8c1f518ea891706846c
	HEAD_REF master
)

vcpkg_cmake_configure(
	SOURCE_PATH "${SOURCE_PATH}"
	OPTIONS
	-DCYPHVR_INSTALL=ON
)

vcpkg_cmake_install()
vcpkg_copy_pdbs()
vcpkg_cmake_config_fixup(PACKAGE_NAME "CyphVR" CONFIG_PATH "lib/cmake/CyphVR")

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/share")

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
