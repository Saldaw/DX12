// Освещение по Фонгу: ambient + diffuse + specular, один направленный источник.

cbuffer cbPerObject : register(b0)
{
    float4x4 gWorld;
    float4x4 gWorldInvTranspose;
    float4x4 gViewProj;
    float4   gEyePos;
    float4   gLightDir;    // направление, В КОТОРОМ светит свет
    float4   gLightColor;
    float4   gAmbient;
    float4   gSpecular;    // rgb - цвет блика, w - степень блеска
};

struct VSIn
{
    float3 pos    : POSITION;
    float3 normal : NORMAL;
    float4 color  : COLOR;
};

struct VSOut
{
    float4 pos      : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float3 normal   : TEXCOORD1;
    float4 color    : COLOR;
};

VSOut VS(VSIn vin)
{
    VSOut vout;
    float4 wp = mul(float4(vin.pos, 1.0f), gWorld);
    vout.worldPos = wp.xyz;
    vout.pos      = mul(wp, gViewProj);
    vout.normal   = mul(float4(vin.normal, 0.0f), gWorldInvTranspose).xyz;
    vout.color    = vin.color;
    return vout;
}

float4 PS(VSOut pin) : SV_Target
{
    float3 N = normalize(pin.normal);
    float3 L = normalize(-gLightDir.xyz);
    float3 V = normalize(gEyePos.xyz - pin.worldPos);
    float3 R = reflect(-L, N);

    float ndotl = saturate(dot(N, L));

    float3 ambient  = gAmbient.rgb * pin.color.rgb;
    float3 diffuse  = ndotl * gLightColor.rgb * pin.color.rgb;
    float3 specular = (ndotl > 0.0f)
        ? pow(saturate(dot(R, V)), gSpecular.w) * gSpecular.rgb * gLightColor.rgb
        : float3(0, 0, 0);

    return float4(saturate(ambient + diffuse + specular), pin.color.a);
}
