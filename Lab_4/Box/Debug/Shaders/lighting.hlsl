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
};

cbuffer cbLights : register(b2)
{
    float3 gEyePosW;
    float3 gDirectionalLight[3];
    float4 gDirectionalLightColor[3];
};

struct VertexIn
{
    float3 PosL  : POSITION;
    float3 NormalL : NORMAL;
    float2 TexC    : TEXCOORD;
    float4 Color   : COLOR;
};

struct VertexOut
{
    float4 PosH    : SV_POSITION;
    float3 PosW    : POSITION;
    float3 NormalW : NORMAL;
    float2 TexC    : TEXCOORD;
    float4 Color   : COLOR;
};

VertexOut VS(VertexIn vin)
{
    VertexOut vout;
    
    vout.PosW = mul(float4(vin.PosL, 1.0f), gWorld).xyz;
    
    vout.NormalW = mul(vin.NormalL, (float3x3)gWorldInvTranspose);
    
    vout.PosH = mul(float4(vin.PosL, 1.0f), gWorldViewProj);
    
    vout.TexC = vin.TexC;
    vout.Color = vin.Color;
    
    return vout;
}

float4 PS(VertexOut pin) : SV_Target
{
    float3 normal = normalize(pin.NormalW);
    
    float3 toEye = normalize(gEyePosW - pin.PosW);
    
    float4 ambient = float4(0.05f, 0.05f, 0.05f, 1.0f);

    float4 diffuse = float4(0.0f, 0.0f, 0.0f, 1.0f);
    float4 specular = float4(0.0f, 0.0f, 0.0f, 1.0f);
    
    float3 lightDir = -gDirectionalLight[0];
    float diffuseFactor = dot(normal, lightDir);
    
    diffuseFactor = max(diffuseFactor, 0.0f);
    
    diffuse = gDiffuseAlbedo * gDirectionalLightColor[0] * diffuseFactor;
    
    float3 reflectedLight = reflect(-lightDir, normal);
    float specFactor = dot(reflectedLight, toEye);
    specFactor = max(specFactor, 0.0f);
    specFactor = pow(specFactor, 32.0f);
    
    specular = gDirectionalLightColor[0] * specFactor;
    
    float4 color = ambient + diffuse + specular;
    
    color = saturate(color);
    
    return color;
}