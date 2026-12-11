// Composites the premultiplied-alpha UI over the HUD-less scene for DLSS Frame Generation.
// DLSS-G presents this image as the real frame and expects Final = UI.rgb + (1 - UI.a) * HUDless.rgb,
// the same relation it uses to recompose the UI on generated frames.

Texture2D<float4> Scene : register(t0);
Texture2D<float4> UI : register(t1);

RWTexture2D<float4> Output : register(u0);

[numthreads(8, 8, 1)] void main(uint3 dispatchID : SV_DispatchThreadID) {
	uint width, height;
	Output.GetDimensions(width, height);
	if (any(dispatchID.xy >= uint2(width, height)))
		return;

	const float4 ui = UI[dispatchID.xy];
	const float3 scene = Scene[dispatchID.xy].rgb;
	Output[dispatchID.xy] = float4(ui.rgb + (1.0 - ui.a) * scene, 1.0);
}
