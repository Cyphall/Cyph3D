vcpkg_check_linkage(ONLY_DYNAMIC_LIBRARY ONLY_DYNAMIC_CRT)

vcpkg_from_github(
	OUT_SOURCE_PATH SOURCE_PATH_SDK
	REPO KhronosGroup/OpenXR-SDK-Source
	REF "release-${VERSION}"
	SHA512 4af064a55171e7119de8fddee7e3b9fabfc01207457fe2a316e549d4b55b7500c6f83b9795a541404f3be58dedb4eb9963896dc59288ab18088442c7c9baffe1
	HEAD_REF main
	PATCHES disable-other-apis.patch
)

vcpkg_from_github(
	OUT_SOURCE_PATH SOURCE_PATH_HPP
	REPO antoineemerit/OpenXR-Hpp
	REF f8b3cceff5d2131fba170622f29fe8f543e3128e
	SHA512 8fec4a3d7ec4b871821c7482f63303789d1bb38cf5912ddb760778142a9fb073bc6b102089abcc33740b04efeb5cc0eb5b8bf650c36b4ab5980aee67bdcad934
	HEAD_REF main
)

vcpkg_find_acquire_program(PYTHON3)

vcpkg_cmake_configure(
	SOURCE_PATH "${SOURCE_PATH_SDK}"
	OPTIONS
	"-DBUILD_CONFORMANCE_TESTS=OFF"
	"-DBUILD_TESTS=OFF"
	"-DBUILD_API_LAYERS=OFF"
	"-DDYNAMIC_LOADER=ON"
	"-DPython3_EXECUTABLE=${PYTHON3}"
)

vcpkg_cmake_install()
vcpkg_copy_pdbs()
if(VCPKG_TARGET_IS_WINDOWS)
	vcpkg_cmake_config_fixup(CONFIG_PATH "cmake")
else()
	vcpkg_cmake_config_fixup(CONFIG_PATH "lib/cmake/openxr")
endif()

vcpkg_execute_required_process(
	COMMAND "${CMAKE_COMMAND}" -E env "OPENXR_REPO=${SOURCE_PATH_SDK}" -- "${PYTHON3}" "${SOURCE_PATH_HPP}/scripts/hpp_genxr.py" -quiet -registry "${SOURCE_PATH_SDK}/specification/registry/xr.xml" -o "${CURRENT_PACKAGES_DIR}/include/openxr"
	WORKING_DIRECTORY "${SOURCE_PATH_HPP}"
	LOGNAME "openxr-hpp"
)

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/share")
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/share/doc")

vcpkg_install_copyright(FILE_LIST
	"${SOURCE_PATH_SDK}/LICENSE"
	"${SOURCE_PATH_HPP}/LICENSE"
)
