vcpkg_from_github(
	OUT_SOURCE_PATH SOURCE_PATH
	REPO Cyphall/CyphVR
	REF "93beaf707469cc6d8e2f2d4e482e3ace079450e4b1d918ec3ee90e9e10167d2d"
	SHA512 265f90c4028942eb461478945e485449cbd4b5b2ed76d2822d2cf53db7f9f399fbd0909f6e714de088d3086cd10d4c9725a4615f1b156a7a1681d72904b11032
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
