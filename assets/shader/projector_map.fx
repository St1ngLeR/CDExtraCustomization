#include "specular_base.fx"

float4x4   SunTM;
texture    SunMap;
float      SilWidth; // Breite der silhouete
float      UpsideDown;

// ------------------------------------------------------------------------
// DiffSamplerClamp - source for the original Tex0 shadow mask
// ------------------------------------------------------------------------
sampler DiffSamplerClamp = sampler_state
{
   Texture = (Diffuse);
   MinFilter = Linear;
   MagFilter = Linear;
   MipFilter = Linear;
   AddressU  = Clamp;
   AddressV  = Clamp;
   AddressW  = Clamp;

   MaxAnisotropy = 8;
};

// ------------------------------------------------------------------------
// SunMapSampler - color and alpha source for Tex1
// ------------------------------------------------------------------------
sampler SunMapSampler = sampler_state
{
   Texture = (SunMap);
   MinFilter = Linear;
   MagFilter = Linear;
   MipFilter = Linear;
   AddressU  = Clamp;
   AddressV  = Clamp;
   AddressW  = Clamp;

   MaxAnisotropy = 8;
};

// ------------------------------------------------------------------------
// PixelShader: PS_ProjektorMap()
// ------------------------------------------------------------------------
float4 PS_ProjektorMap (VERTEX vertex) : COLOR
{
   // Tex0: black shadow layer underneath Tex1.
   // Keep the original indirect-shadow alpha calculation unchanged.
   float alphaTex0 = tex2D(DiffSamplerClamp, vertex.Tex0).a
                   * SunState
                   * clamp(0 - vertex.Tex0.z, 0, 1);

   // Tex1: mirrored color texture. Its alpha comes only from SunMap;
   // it is not replaced or multiplied by Tex0's alpha.
   float4 tex1Color = tex2D(SunMapSampler, vertex.Tex1.xy);
   float alphaTex1 = saturate(tex1Color.a) * SunState * clamp(0 - vertex.Tex1.z, 0, 1);

   // Layer order: Tex0 (black) is behind Tex1 (color).
   // Return premultiplied RGB so SRCBLEND=ONE preserves the correct
   // transparency without applying the combined alpha to Tex1 twice.
   float outAlpha = alphaTex1 + alphaTex0 * (1.0 - alphaTex1);
   float3 outRgb = tex1Color.rgb * alphaTex1;

   return float4(outRgb, outAlpha);
}

// ------------------------------------------------------------------------
// VertexShader: VS_ProjektorMap
// ------------------------------------------------------------------------
VERTEX VS_ProjektorMap (float4 P : POSITION0, float3 N : NORMAL0, float2 tc : TEXCOORD0, float4 col : COLOR0, float4 colspec : COLOR1)
{
   VERTEX Out = (VERTEX) 0;

   Out.Pos = mul(P, TM);    // Transform from object space into screen space
   Out.Pos.z *= 0.9999;

   // Original Tex0 projection coordinates.
   Out.Tex0 = mul(P, TMWorld);
   float swap = Out.Tex0.y;
   Out.Tex0.y = SpecularPower * Out.Tex0.z + 0.5; // height scale
   Out.Tex0.x = Out.Tex0.x * Fullstrength + 0.5;  // width scale
   Out.Tex0.z = swap * UpsideDown;

   // Tex1 copies the final Tex0 coordinates, mirrored horizontally.
   // Its sampling is therefore independent of SunTM / sun direction.
   Out.Tex1 = Out.Tex0;
   Out.Tex1.x = 1.0 - Out.Tex1.x;

   Out.ColorSpec = colspec;

   return Out;
}

// ------------------------------------------------------------------------
// Full Quality Technique using Vertex and Pixelshader 2.0
// ------------------------------------------------------------------------
technique tec0
{
   pass p0
   {
      zfunc = lessequal;
      ZWRITEENABLE = true;
      alphablendenable = true;
      srcblend = one;
      destblend = invsrcalpha;
      alphatestenable = false;
      VertexShader = compile vs_2_0 VS_ProjektorMap();
      PixelShader = compile ps_2_0 PS_ProjektorMap();
   }
}

// ************************************************************************
// EOF
// ************************************************************************
