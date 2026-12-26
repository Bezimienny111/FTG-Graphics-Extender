// FTG draws into a 16-bit desktop surface. Expand RGB565 on the GPU at native resolution.
Texture2D<uint> frame : register(t0);
Texture2D<uint> terrain : register(t1);
Texture2D<uint> original : register(t2);
uint ReadOriginal(int2 q) { return original.Load(int3(q, 0)); }
cbuffer FilterSettings : register(b0) { int4 region; int4 meta; int4 dims; int4 bounds; };
uint ReadMap(int2 q) { return terrain.Load(int3(q, 0)); }
uint Wind(int x, int y) {
    return terrain.Load(int3(x & 511, dims.z + (y & 511), 0));
}
uint Zone(int2 q) {
    uint packedZone = terrain.Load(int3(region.z + (q.x >> 1), q.y, 0));
    return (packedZone >> ((q.x & 1) * 8)) & 255u;
}
bool IsSea(int2 q) {
    uint bits = terrain.Load(int3(region.z + (q.x >> 4), q.y, 0));
    return (bits & (1u << (q.x & 15))) != 0u;
}
#include "map_light.inc"

float4 Vertex(uint id : SV_VertexID) : SV_Position {
    return float4(id == 1 ? 3 : -1, id == 2 ? -3 : 1, 0, 1);
}

float4 Pixel(float4 position : SV_Position) : SV_Target {
    uint rgb = frame.Load(int3(position.xy, 0));
    return float4(Illuminate(int2(position.xy), rgb), 1);
}
