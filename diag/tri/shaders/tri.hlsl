// Referência: o que os bytecodes de tools/gen_dxbc.py implementam (montados à mão).
float4 VSMain(float2 pos : POSITION) : SV_Position { return float4(pos, 0.0, 1.0); }
float4 PSMain() : SV_Target { return float4(1.0, 0.0, 0.0, 1.0); }
