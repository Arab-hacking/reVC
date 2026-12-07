#include "VehicleMaterialClassify.h"
#include "VehicleNormalSmooth.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

static void TestMaterialClassification()
{
    customveh::VehicleMatInput base;
    std::memset(&base, 0, sizeof(base));
    base.r = 255; base.g = 255; base.b = 255; base.a = 255;

    // Body paint via editable flag
    {
        auto in = base;
        in.isEditablePaint = true;
        in.texName = "white";
        assert(customveh::ClassifyVehicleMaterial(in) == customveh::MAT_ROLE_BODY_PAINT);
    }
    // Body paint via BR livery / body texture
    {
        auto in = base;
        in.frameName = "chassis";
        in.texName = "remapvehicles";
        assert(customveh::ClassifyVehicleMaterial(in) == customveh::MAT_ROLE_BODY_PAINT);
    }
    // Body paint on tuning spoiler via editable color marker even before registration
    {
        auto in = base;
        in.r = 60; in.g = 255; in.b = 0;
        in.frameName = "spoiler";
        assert(customveh::ClassifyVehicleMaterial(in) == customveh::MAT_ROLE_BODY_PAINT);
    }
    // Chrome material and chrome exhaust override
    {
        auto in = base;
        in.frameName = "exhaust";
        in.texName = "chrome_metal";
        assert(customveh::ClassifyVehicleMaterial(in) == customveh::MAT_ROLE_CHROME);
    }
    {
        auto in = base;
        in.texName = "bumper_trim";
        in.rawStructSpecular = 1.0f;
        assert(customveh::ClassifyVehicleMaterial(in) == customveh::MAT_ROLE_CHROME);
    }
    // Glass via alpha and via name
    {
        auto in = base;
        in.a = 128;
        assert(customveh::ClassifyVehicleMaterial(in) == customveh::MAT_ROLE_GLASS);
    }
    {
        auto in = base;
        in.frameName = "windscreen_ok";
        assert(customveh::ClassifyVehicleMaterial(in) == customveh::MAT_ROLE_GLASS);
    }
    // Tire / matte interior
    {
        auto in = base;
        in.texName = "vehicletyres128";
        assert(customveh::ClassifyVehicleMaterial(in) == customveh::MAT_ROLE_TIRE_MATTE);
    }
    {
        auto in = base;
        in.frameName = "interior_dash";
        in.texName = "leather_black";
        assert(customveh::ClassifyVehicleMaterial(in) == customveh::MAT_ROLE_TIRE_MATTE);
    }
    // Lamps (both marker and lights texture)
    {
        auto in = base;
        in.texName = "vehiclelights128";
        assert(customveh::ClassifyVehicleMaterial(in) == customveh::MAT_ROLE_LAMP);
    }
    {
        auto in = base;
        in.r = 255; in.g = 175; in.b = 0;
        assert(customveh::ClassifyVehicleMaterial(in) == customveh::MAT_ROLE_LAMP);
    }
}

static void TestNormalSmoothing()
{
    // 1. Curved seam test: two quads tilted at 30 degrees with SPLIT vertices along the seam
    // Left quad lies in XY plane (normal (0, 0, 1)).
    // Right quad tilts down by 30 deg: dx = cos(30), dz = -sin(30), normal (sin(30), 0, cos(30)) = (0.5, 0, 0.8660254).
    const float c30 = 0.86602540f;
    const float s30 = 0.5f;
    customveh::SmoothVec3 positions[8] = {
        {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {-1.0f, 1.0f, 0.0f},
        { 0.0f, 0.0f, 0.0f}, {c30,  0.0f, -s30}, {c30,  1.0f, -s30}, { 0.0f, 1.0f, 0.0f}
    };
    customveh::SmoothTri tris[4] = {
        {{0, 1, 2}}, {{0, 2, 3}},
        {{4, 5, 6}}, {{4, 6, 7}}
    };
    customveh::SmoothVec3 out[8];
    assert(customveh::SmoothMeshNormals(positions, 8, tris, 4, nullptr, out, 58.0f));
    // Seam vertices 1 & 4 (and 2 & 7) must be welded smoothly and share unit normals
    assert(std::fabs(out[1].x - out[4].x) < 1e-4f);
    assert(std::fabs(out[1].y - out[4].y) < 1e-4f);
    assert(std::fabs(out[1].z - out[4].z) < 1e-4f);
    assert(out[1].x > 0.2f && out[1].z > 0.9f); // smooth average between (0,0,1) and (0.5,0,0.866)
    float len1 = std::sqrt(out[1].x * out[1].x + out[1].y * out[1].y + out[1].z * out[1].z);
    assert(std::fabs(len1 - 1.0f) < 1e-4f);

    // 2. Hard 90-degree crease test with split seam vertices: must NOT blend across 90-deg crease
    customveh::SmoothVec3 creasePos[8] = {
        {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {-1.0f, 1.0f, 0.0f},
        { 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f,-1.0f}, {0.0f, 1.0f,-1.0f}, { 0.0f, 1.0f, 0.0f}
    };
    assert(customveh::SmoothMeshNormals(creasePos, 8, tris, 4, nullptr, out, 58.0f));
    // Top face seam vertex 1 keeps (0, 0, 1); side face seam vertex 4 keeps (1, 0, 0)
    assert(std::fabs(out[1].x) < 1e-4f && std::fabs(out[1].z - 1.0f) < 1e-4f);
    assert(std::fabs(out[4].x - 1.0f) < 1e-4f && std::fabs(out[4].z) < 1e-4f);

    // 3. Back-to-back overlapping double-sided triangles must NOT cancel each other to zero
    customveh::SmoothVec3 dblPos[6] = {
        {0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f},
        {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}
    };
    customveh::SmoothTri dblTris[2] = {{{0, 1, 2}}, {{3, 4, 5}}};
    customveh::SmoothVec3 dblOut[6];
    assert(customveh::SmoothMeshNormals(dblPos, 6, dblTris, 2, nullptr, dblOut, 58.0f));
    assert(std::fabs(dblOut[0].z - 1.0f) < 1e-4f);
    assert(std::fabs(dblOut[3].z + 1.0f) < 1e-4f);

    // 4. Degenerate triangle + fallback test
    customveh::SmoothVec3 degPos[3] = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}};
    customveh::SmoothTri degTri[1] = {{{0, 1, 2}}};
    customveh::SmoothVec3 existing[3] = {{0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};
    customveh::SmoothVec3 degOut[3];
    assert(customveh::SmoothMeshNormals(degPos, 3, degTri, 1, existing, degOut, 58.0f));
    assert(std::fabs(degOut[0].y - 1.0f) < 1e-4f);
}

int main()
{
    const unsigned char markers[][3] = {{60,255,0},{255,0,175},{0,255,255},{255,0,255}};
    for(int i = 0; i < 4; ++i){
        int slot = 0;
        assert(customveh::IsEditableCarColorMarker(markers[i][0], markers[i][1], markers[i][2], slot));
        assert(slot == i + 1);
    }
    int slot = 7;
    assert(!customveh::IsEditableCarColorMarker(255,255,255,slot) && slot == 0);
    assert(customveh::IsBRBodyRemap("remapvehicles"));
    assert(customveh::IsBRBodyRemap("remapvehiclessnow"));
    const char *nonPaint[] = {nullptr, "", "rem", "remaptoner", "remaptonersnow", "plate_remap", "platem_remap", "custom_toner", "vehiclelights128"};
    for(const char *name : nonPaint){
        assert(!customveh::IsBRBodyRemap(name));
        assert(!customveh::IsLikelyBodyShellPaint("chassis",name,255));
    }
    assert(customveh::IsLikelyBodyShellPaint("chassis", "remapvehicles",255));

    TestMaterialClassification();
    TestNormalSmoothing();
    std::puts("VehicleMaterialChannelsTests: ALL PASSED");
}
