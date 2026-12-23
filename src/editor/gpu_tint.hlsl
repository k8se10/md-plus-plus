// TintPixels from ui/glass.cpp, for the graphics card. Change both together:
// tests/glass_test.cpp compares them for every colour.
Texture2D<float4> drawn : register(t0);
cbuffer Glass : register(b0) {
    int3 page;  // What it was drawn on, 0 to 255.
    uint least;  // How solid the page itself stays, 0 to 255.
};

float4 main(float4 place : SV_Position) : SV_Target {
    const uint kFirmness = 8, kPart = 5;
    const int3 pixel = int3(round(drawn.Load(int3(place.xy, 0)).rgb * 255));
    const int3 apart = abs(pixel - page);
    const uint distance = max(apart.r, max(apart.g, apart.b));
    const uint alpha = least + (255 - least) * min(255, distance * kFirmness / kPart) / 255;
    const int3 color = clamp(pixel - int3(uint3(page) * (255 - alpha) / 255), 0, int(alpha));
    return float4(color, alpha) / 255;
}
