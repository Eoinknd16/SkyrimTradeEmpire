// Offline art generator. Link against nifly 108d7d6 (C++17).
// Shop dimensions are in Skyrim units. Entrance faces local -Y.
#include "NifFile.hpp"
#include "bhk.hpp"
#include <iostream>
#include <map>
#include <cmath>
#include <cassert>
using namespace nifly;

struct Surface {
    std::vector<Vector3> pos, normals;
    std::vector<Vector2> uv;
    std::vector<Triangle> triangles;
};
int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) return 1;
    const std::string kind = argc == 3 ? argv[2] : "hall";
    if (kind!="hall" && kind!="stand" && kind!="till") return 1;
    NifFile file;
    file.Create(NiVersion::getSSE());
    auto& hdr = file.GetHeader();
    // Fixtures are world objects. Give them a fade root and explicit opaque,
    // rigid lighting rather than inheriting the generic export defaults.
    if (kind!="hall") hdr.ReplaceBlock(0,std::make_unique<BSFadeNode>());
    auto root = file.GetRootNode();
    if (kind!="hall") root->flags=14;
    root->name.get() = kind=="hall" ? "MerchantHall" : (kind=="stand" ? "MarketDesk" : "CountingBox");
    auto bsx = std::make_unique<BSXFlags>();
    bsx->integerData = BSX_HAVOK;
    bsx->name.get() = "BSX";
    root->extraDataRefs.AddBlockRef(hdr.AddBlock(std::move(bsx)));
    auto list = std::make_unique<bhkListShape>();
    std::map<std::string,Surface> surfaces;
    auto box = [&](std::string texture,float x,float y,float z,float w,float d,float h,bool solid=false,float pitch=0) {
        const float extent[]{w,d,h};
        auto rotate = [=](Vector3 p) {
            float a = std::cos(pitch), b = std::sin(pitch);
            return Vector3{a*p.x-b*p.z,p.y,b*p.x+a*p.z};
        };
        auto& mesh = surfaces[texture];
        for (int axis=0;axis<3;++axis) for (int sign:{-1,1}) {
            int u=(axis+1)%3, v=(axis+2)%3;
            Vector3 n{}; n[axis]=float(sign);
            auto first=static_cast<uint16_t>(mesh.pos.size());
            for(int corner:{0,1,3,2}) {
                Vector3 p{};
                p[axis]=extent[axis]*sign/2;
                p[u]=extent[u]*((corner&1)-0.5f)*sign;
                p[v]=extent[v]*((corner>>1)-0.5f);
                mesh.pos.push_back(rotate(p)+Vector3{x,y,z});
                mesh.normals.push_back(rotate(n));
                const float tu=(corner&1)*extent[u]/128;
                const float tv=(corner>>1)*extent[v]/128;
                mesh.uv.emplace_back(axis==1?tv:tu,axis==1?tu:tv);
            }
            mesh.triangles.emplace_back(first,first+1,first+2);
            mesh.triangles.emplace_back(first,first+2,first+3);
        }
        if (!solid) return;
        auto convex=std::make_unique<bhkConvexVerticesShape>();
        convex->SetMaterial(500811281u); // wood
        convex->radius=0.005f;
        constexpr float scale=1.f/69.99125f;
        for(int i=0;i<8;i++){
            Vector3 p=rotate({(i&1?w:-w)/2,(i&2?d:-d)/2,(i&4?h:-h)/2});
            Vector4 point{(p.x+x)*scale,(p.y+y)*scale,(p.z+z)*scale,0};
            convex->verts.push_back(point);
        }
        for(int a=0;a<3;++a)for(int s:{-1,1}) {
            Vector3 basis{}; basis[a]=float(s);
            auto n=rotate(basis);
            Vector4 plane{n.x,n.y,n.z,-(n.x*x+n.y*y+n.z*z+extent[a]/2)*scale};
            convex->normals.push_back(plane);
        }
        list->subShapeRefs.AddBlockRef(hdr.AddBlock(std::move(convex)));
        HavokFilter filter{};
        list->filters.push_back(filter);
    };
    if(kind!="hall"){
        // Portable oak trestle, painted panel and the same scales as the hall.
        const bool stand = kind=="stand";
        if (stand) {
            box("oak",0,0,32,62,30,62,true);
            box("beam",0,0,63,70,36,4,true);
            box("paint",0,-15.7f,35,54,2,45);
            for (int j:{-1,1}) {
                box("beam",30*j,0,31,6,34,62);
                box("beam",30*j,0,3,9,36,6);
                box("brass",30*j,-17,50,6,1,5);
                box("brass",0,-17,35+19*j,52,1,1.3f);
                box("brass",13*j,-17,37,1,1,9);
                box("brass",13*j,-17,32,9,1,2);
            }
            box("brass",0,-17,42,29,1,2);
            box("brass",0,-17,35,2,1,22);
            box("brass",0,-17,24,12,1,2);
            // Bound daybook, parchment leaves and ribbon.
            box("paint",-13,0,66,21,24,2);
            box("plaster",-13,0,67.5f,20,23,1);
            for(int i=0;i<6;i++) box("beam",-13,7-i*2.7f,68.1f,13+i%3,0.3f,0.1f);
            box("paint",-20,0,68.3f,1,25,0.3f);
        }
        const float x=stand?15.f:0.f,z=stand?65.f:0.f;
        box("oak",x,0,z+7,26,17,14,true);
        box("beam",x,0,z+14,28,18,3);
        box("brass",x,0,z+16,14,2,1);
        box("beam",x,0,z+16.5f,11,1,0.5f);
        for(int j:{-1,1}) {
            box("brass",x+9*j,0,z+15.7f,2,18.5f,1);
            box("brass",x+9*j,-8.7f,z+8,2,1,15);
            box("brass",x+9*j,8.7f,z+8,2,1,15);
            box("brass",x+9*j,-9.4f,z+3,1,0.8f,1);
        }
        box("brass",x,-9,z+10,5,1.6f,7);
        box("beam",x,-10,z+10,1,1,3);
    } else {
        // Raised floor and a low threshold with a clear 136-unit opening.
        box("oak",0,0,-13,320,304,42,true);
        box("stone",0,-159,-10,146,16,30,true);
        box("plaster",0,146,103,320,12,190,true);
        for(int s:{-1,1}){
            box("plaster",154*s,0,103,12,292,190,true);
            box("plaster",114*s,-146,103,92,12,190,true);
            box("stone",154*s,0,16,16,300,42);
            box("stone",114*s,-146,16,92,16,42);
            for(int j:{-1,0,1}) box("beam",154*s,142*j,101,18,18,198);
            box("beam",68*s,-146,102,12,18,196);
            box("beam",154*s,0,188,20,308,18);
            for(int j:{-1,1}) {
                box("beam",114*s,146*j,96,91,16,9);
                box("beam",106*s,146*j,66,7,17,85, false,0.82f*s);
            }
            // Tall recessed windows and brass lattice.
            for(int side:{-1,1}){
                box("glass",154*s,70*side,117,14,80,74);
                for(int k=-2;k<=2;k++) box("beam",154*s,70*side+20*k,117,16,3,78);
                for(int k:{-1,0,1}) box("beam",154*s,70*side,117+36*k,17,86,4);
            }
            const float slope=-0.49f*s;
            box("slate",88*s,0,246,202,346,10,true,slope);
            for(int row=0;row<10;row++)
                box("beam",s*(10+18*row),0,298-9.6f*row,3,350,4,false,slope);
            for(int j:{-1,1}){
                box("beam",88*s,j*174,246,205,10,14,false,slope);
                box("brass",88*s,j*180,246,205,2,3,false,slope);
            }
        }
        for(int j:{-1,1}){
            box("beam",0,j*146,192,328,18,20,true);
            for(int i=0;i<10;i++) box("oak",0,j*146,206+i*9,316-31*i,12,10);
            box("beam",0,j*146,240,12,18,90);
        }
        box("beam",0,0,298,16,362,14);
        // Suspended painted trade sign with gilded balance motif.
        box("paint",0,-163,203,134,8,42);
        for(int s:{-1,1}){
            box("brass",0,-168,203+s*19,134,2,3);
            box("brass",s*64,-168,203,3,2,38);
            box("brass",s*27,-169,201,2,2,15);
            box("brass",s*27,-169,194,17,2,3);
        }
        box("brass",0,-169,209,59,2,3);
        box("brass",0,-169,202,4,2,28);
        box("brass",0,-169,190,20,2,4);
        // Sales desk, stock shelves, crates and a runner.
        box("paint",0,-42,8.5f,106,210,1);
        for(int s:{-1,1})box("brass",s*48,-42,9.3f,2,210,1);
        box("oak",-29,44,40,180,40,64,true);
        box("beam",-29,44,75,188,49,7);
        for(int j=-1;j<2;j++) {
            box("paint",-29+j*56,23,41,48,3,43);
            box("brass",-29+j*56,20,41,16,3,16,false,0.7854f);
        }
        box("beam",0,123,76,254,28,138,true);
        for(int j=0;j<3;j++){
            box("oak",0,103,31+j*42,258,23,5);
            for(int k=0;k<8;k++){
                const int height=15+(5*k+7*j)%17;
                box((k+j)%3?"oak":"paint",k*30-105,103,34+j*42+height/2,24,19,height);
                box("brass",k*30-105,92,43+j*42,10,2,4);
            }
        }
    }
    for(auto& [name,mesh] : surfaces){
        auto shape=file.CreateShapeFromData(name,&mesh.pos,&mesh.triangles,&mesh.uv,&mesh.normals);
        std::string diffuse="textures\\TradeEmpire\\"+name+".dds", normal="textures\\TradeEmpire\\surface_n.dds";
        file.SetTextureSlot(shape,diffuse,0);
        file.SetTextureSlot(shape,normal,1);
        if (kind!="hall") {
            auto* shader=dynamic_cast<BSLightingShaderProperty*>(file.GetShader(shape));
            if (!shader) return 4;
            shader->shaderFlags1=SLSF1_SPECULAR | SLSF1_RECEIVE_SHADOWS | SLSF1_CAST_SHADOWS | SLSF1_ZBUFFER_TEST;
            shader->shaderFlags2=SLSF2_ZBUFFER_WRITE | SLSF2_DOUBLE_SIDED | SLSF2_NO_FADE;
            shader->alpha=1.f;
            shape->flags=14;
            shape->UpdateBounds();
        }
        file.GetShader(shape)->SetSpecularStrength(name=="brass"?0.6f:0.08f);
    }
    auto body=std::make_unique<bhkRigidBody>();
    body->shapeRef.index=hdr.AddBlock(std::move(list));
    body->motionSystem=7; body->qualityType=1; body->mass=0; body->broadPhaseType=1;
    auto col=std::make_unique<bhkCollisionObject>();
    col->targetRef.index=file.GetBlockID(root);
    col->bodyRef.index=hdr.AddBlock(std::move(body));
    root->collisionRef.index=hdr.AddBlock(std::move(col));
    if(file.Save(argv[1])) return 2;
    NifFile check;
    if(check.Load(argv[1]) || check.GetShapes().size()!=surfaces.size()) return 3;
    if (kind!="hall") {
        auto* loaded=check.GetRootNode();
        if (!dynamic_cast<BSFadeNode*>(loaded) || (loaded->flags&1) ||
            loaded->childRefs.GetSize()!=surfaces.size()) return 5;
        for(auto* shape:check.GetShapes()) {
            auto* shader=dynamic_cast<BSLightingShaderProperty*>(check.GetShader(shape));
            if (!shader || shader->GetAlpha()!=1.f || shader->IsSkinned() || shape->IsSkinned() ||
                (shape->flags&1) || !shape->GetNumTriangles() || !(shape->GetBounds().radius>0) ||
                !shape->HasUVs() || !shape->HasTangents() || !shape->HasNormals() ||
                !(shader->shaderFlags2&SLSF2_DOUBLE_SIDED)) return 6;
        }
    }
    auto& header=check.GetHeader();
    auto c=header.GetBlock<bhkCollisionObject>(check.GetRootNode()->collisionRef.index);
    auto b=header.GetBlock<bhkRigidBody>(c->bodyRef.index);
    auto l=header.GetBlock<bhkListShape>(b->shapeRef.index);
    std::cout << check.GetShapes().size()<<" surfaces, "<<l->subShapeRefs.GetSize()<<" hulls\n";
}
