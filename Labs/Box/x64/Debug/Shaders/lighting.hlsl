cbuffer cbPerObject : register(b0)
{
    float4x4 gWorldViewProj;
    float4x4 gWorld;
    float4x4 gWorldInvTranspose;
};

cbuffer cbMaterial : register(b1)
{
    float4 gDiffuseAlbedo;
    float3 gFresnelR0;
    float gRoughness;
    float4x4 gMatTransform;
    float2 gUVOffset;
    float2 gUVScale;
    float gTime;
    float gTextureIndex;
};

cbuffer cbLights : register(b2)
{
    float3 gEyePosW;
    float3 gDirectionalLight[3];
    float4 gDirectionalLightColor[3];
};

Texture2D gDiffuseTextures[44] : register(t0);
SamplerState gSampler : register(s0);

struct VertexIn
{
    float3 PosL : POSITION;
    float3 NormalL : NORMAL;
    float2 TexC : TEXCOORD;
    float4 Color : COLOR;
};

struct VertexOut
{
    float4 PosH : SV_POSITION;
    float3 PosW : POSITION;
    float3 NormalW : NORMAL;
    float2 TexC : TEXCOORD;
    float4 Color : COLOR;
};

VertexOut VS(VertexIn vin)
{
    VertexOut vout;
    vout.PosW = mul(float4(vin.PosL, 1.0f), gWorld).xyz;
    vout.NormalW = mul(vin.NormalL, (float3x3)gWorldInvTranspose);
    vout.PosH = mul(float4(vin.PosL, 1.0f), gWorldViewProj);
    
    float2 uv = vin.TexC * gUVScale + gUVOffset;
    
    vout.TexC = uv;
    vout.Color = vin.Color;
    return vout;
}

float4 PS(VertexOut pin) : SV_Target
{
    float3 normal = normalize(pin.NormalW);
    float3 toEye = normalize(gEyePosW - pin.PosW);
    int texIndex = clamp((int)gTextureIndex, 0, 43);
    float4 diffuseColor = gDiffuseTextures[texIndex].Sample(gSampler, pin.TexC);
    float4 ambient = float4(0.05f, 0.05f, 0.05f, 1.0f) * diffuseColor;
    float4 diffuse = float4(0.0f, 0.0f, 0.0f, 1.0f);
    float4 specular = float4(0.0f, 0.0f, 0.0f, 1.0f);
    float3 lightDir = -gDirectionalLight[0];
    float diffuseFactor = max(dot(normal, lightDir), 0.0f);
    diffuse = gDiffuseAlbedo * diffuseColor * gDirectionalLightColor[0] * diffuseFactor;
    float3 reflectedLight = reflect(-lightDir, normal);
    float specFactor = pow(max(dot(reflectedLight, toEye), 0.0f), 32.0f);
    specular = gDirectionalLightColor[0] * specFactor;
    return saturate(ambient + diffuse + specular);
}