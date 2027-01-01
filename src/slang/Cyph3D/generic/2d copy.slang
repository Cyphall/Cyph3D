cbuffer Parameters
{
	uint2 u_extent;
	Texture2D<>::Handle u_src;
	WTexture2D<>::Handle u_dst;
};

[[shader("compute")]]
[[numthreads(16, 16, 1)]]
void main(uint2 tid : SV_DispatchThreadID)
{
	if (any(tid >= u_extent))
		return;

	u_dst.Store(tid, u_src.Load(uint3(tid, 0)));
}