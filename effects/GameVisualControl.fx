#include "ReShade.fxh"

uniform float Brightness < ui_label = "Brightness"; ui_type = "slider"; ui_min = -1.0; ui_max = 1.0; > = 0.0;
uniform float Contrast < ui_label = "Contrast"; ui_type = "slider"; ui_min = 0.0; ui_max = 2.0; > = 1.0;
uniform float Saturation < ui_label = "Saturation"; ui_type = "slider"; ui_min = 0.0; ui_max = 2.0; > = 1.0;
uniform float LevelPlus < ui_label = "LevelPlus"; ui_tooltip = "Subtle black/white input level expansion."; ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; > = 0.0;

float4 GVC_ColorGradePS(float4 position : SV_Position, float2 texcoord : TEXCOORD) : SV_Target
{
    float4 source = tex2D(ReShade::BackBuffer, texcoord);
    float3 color = (source.rgb - 0.5) * Contrast + 0.5;
    color += Brightness;

    float luma = dot(color, float3(0.2126, 0.7152, 0.0722));
    color = lerp(luma.xxx, color, Saturation);

    float blackPoint = LevelPlus * 0.035;
    color = saturate((color - blackPoint) / max(1.0 - 2.0 * blackPoint, 0.001));
    return float4(color, source.a);
}

technique GVC_ColorGrade
{
    pass
    {
        VertexShader = PostProcessVS;
        PixelShader = GVC_ColorGradePS;
    }
}
