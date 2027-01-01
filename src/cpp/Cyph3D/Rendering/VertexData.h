#pragma once

#include <CyphGPU/ShaderTypes.hpp>

namespace c3d
{
struct PositionVertexData
{
	cgpu::shader_types::float3 pos;
};

struct MaterialVertexData
{
	cgpu::shader_types::float2 texCoord;
	cgpu::shader_types::float3 normal;
	cgpu::shader_types::float4 tangent;
};
}
