cbuffer Parameters
{
	float3x3 u_skyboxRotation;
	float2 u_invExtentF;
	TextureCube<>::Handle u_image;
	SamplerState::Handle u_sampler;

	float3 u_rayDirectionsTL[2];
	float3 u_rayDirectionsTR[2];
	float3 u_rayDirectionsBL[2];
	float3 u_rayDirectionsBR[2];
};

struct VIn
{
	uint vertexIndex : SV_VulkanVertexID;
};

struct V2F
{
	float4 rasterPosition : SV_Position;
};

struct FOut
{
	float4 color : SV_Target0;
};

// https://www.saschawillems.de/blog/2016/08/13/vulkan-tutorial-on-rendering-a-fullscreen-quad-without-buffers/
[[shader("vertex")]]
V2F main(VIn input)
{
	float2 texCoord = float2(input.vertexIndex & 2, (input.vertexIndex << 1) & 2);

	V2F output;
	output.rasterPosition = float4(texCoord * 2.0 - 1.0, 1.0, 1.0);
	return output;
}

[[shader("fragment")]]
FOut main(V2F input, uint viewIndex : SV_ViewID)
{
	float2 screenUV = input.rasterPosition.xy * u_invExtentF;
	float3 topRayDir = lerp(u_rayDirectionsTL[viewIndex], u_rayDirectionsTR[viewIndex], screenUV.x);
	float3 bottomRayDir = lerp(u_rayDirectionsBL[viewIndex], u_rayDirectionsBR[viewIndex], screenUV.x);
	float3 dir = normalize(lerp(topRayDir, bottomRayDir, screenUV.y));
	dir.z *= -1.0;
	dir = mul(u_skyboxRotation, dir);

	FOut output;
	output.color = float4(u_image.Sample(u_sampler, dir).rgb, 1);
	return output;
}