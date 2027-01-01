#include "../common/vertex types.slang"

cbuffer Parameters
{
	PositionVertexData* u_vertexList;

	float4x4 u_mvpMatrices[2];
};

struct VIn
{
	uint vertexIndex : SV_VulkanVertexID;
	uint viewIndex : SV_ViewID;
};

struct VOut
{
	float4 rasterPosition : SV_Position;
};

[[shader("vertex")]]
VOut main(VIn input)
{
	PositionVertexData vertex = u_vertexList[input.vertexIndex];

	VOut output;
	output.rasterPosition = mul(u_mvpMatrices[input.viewIndex], float4(vertex.pos, 1.0));
	return output;
}