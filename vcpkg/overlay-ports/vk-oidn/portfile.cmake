vcpkg_from_github(
	OUT_SOURCE_PATH SOURCE_PATH
	REPO nvpro-samples/vk_oidn
	REF "v${VERSION}"
	SHA512 048a8b566cf305c4c5bc755e113ade8ae8332b9efea11acd62cb2429e781fc9ca4b6070e4f34df87c0e3d3cd42de94827356f4bd58323ff7abcf7d32bab90280
	HEAD_REF main
)

vcpkg_cmake_configure(
	SOURCE_PATH "${SOURCE_PATH}"
	OPTIONS
		-DVK_OIDN_EMBED_WEIGHTS=ON
		-DVK_OIDN_BUILD_TESTS=OFF
		-DVK_OIDN_INSTALL=ON
)

vcpkg_cmake_install()
vcpkg_copy_pdbs()
vcpkg_cmake_config_fixup(PACKAGE_NAME "vk_oidn" CONFIG_PATH "lib/cmake/vk_oidn")

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")
file(REMOVE
	"${CURRENT_PACKAGES_DIR}/LICENSE"
	"${CURRENT_PACKAGES_DIR}/NOTICE"
	"${CURRENT_PACKAGES_DIR}/README.md"
	"${CURRENT_PACKAGES_DIR}/debug/LICENSE"
	"${CURRENT_PACKAGES_DIR}/debug/NOTICE"
	"${CURRENT_PACKAGES_DIR}/debug/README.md"
)

vcpkg_install_copyright(FILE_LIST
	"${SOURCE_PATH}/LICENSE"
	"${SOURCE_PATH}/NOTICE"
)
