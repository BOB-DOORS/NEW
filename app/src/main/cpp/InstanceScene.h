#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace instance_scene {
constexpr size_t kStride = 15;
constexpr size_t kMaxInstances = 512;
constexpr size_t kMaxVertices = 250000;

struct Vertex {
    float p[3];
    float n[3];
    float c[3];
    float material[2];
};

struct Bounds {
    std::array<float,3> center{0.0f,0.0f,0.0f};
    float radius = 1.0f;
};

using Vec3 = std::array<float,3>;

inline Vec3 normalize(Vec3 v) {
    const float d=std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
    if(d<1.0e-7f) return {0.0f,1.0f,0.0f};
    return {v[0]/d,v[1]/d,v[2]/d};
}

struct Instance {
    int shape;
    Vec3 position;
    Vec3 size;
    Vec3 rotation;
    Vec3 color;
    float roughness;
    float metallic;
};

inline Vec3 rotate(Vec3 v,const Vec3& degrees) {
    constexpr float kRad=0.01745329251994329577f;
    const float x=degrees[0]*kRad,y=degrees[1]*kRad,z=degrees[2]*kRad;
    const float cx=std::cos(x),sx=std::sin(x);
    const float cy=std::cos(y),sy=std::sin(y);
    const float cz=std::cos(z),sz=std::sin(z);
    const Vec3 rx={v[0],cx*v[1]-sx*v[2],sx*v[1]+cx*v[2]};
    const Vec3 ry={cy*rx[0]+sy*rx[2],rx[1],-sy*rx[0]+cy*rx[2]};
    return {cz*ry[0]-sz*ry[1],sz*ry[0]+cz*ry[1],ry[2]};
}

inline Vec3 positionToWorld(const Vec3& p,const Instance& i) {
    Vec3 scaled={p[0]*i.size[0],p[1]*i.size[1],p[2]*i.size[2]};
    Vec3 r=rotate(scaled,i.rotation);
    return {r[0]+i.position[0],r[1]+i.position[1],r[2]+i.position[2]};
}

inline Vec3 normalToWorld(const Vec3& n,const Instance& i) {
    return normalize(rotate({n[0]/i.size[0],n[1]/i.size[1],n[2]/i.size[2]},i.rotation));
}

inline void emit(std::vector<Vertex>& out,const Vec3& p,const Vec3& n,const Instance& i) {
    if(out.size()>=kMaxVertices) throw std::runtime_error("Instance scene exceeds the vertex budget");
    const Vec3 wp=positionToWorld(p,i),wn=normalToWorld(n,i);
    Vertex v{};
    for(int k=0;k<3;k++) {
        v.p[k]=wp[k];
        v.n[k]=wn[k];
        v.c[k]=i.color[k];
    }
    v.material[0]=i.roughness;
    v.material[1]=i.metallic;
    out.push_back(v);
}

inline void triangle(std::vector<Vertex>& out,const Vec3& a,const Vec3& b,const Vec3& c,
                     const Vec3& na,const Vec3& nb,const Vec3& nc,const Instance& i) {
    emit(out,a,na,i); emit(out,b,nb,i); emit(out,c,nc,i);
}

inline void buildBlock(std::vector<Vertex>& out,const Instance& i) {
    const Vec3 p[8]={
        {-0.5f,-0.5f,-0.5f},{0.5f,-0.5f,-0.5f},
        {0.5f,0.5f,-0.5f},{-0.5f,0.5f,-0.5f},
        {-0.5f,-0.5f,0.5f},{0.5f,-0.5f,0.5f},
        {0.5f,0.5f,0.5f},{-0.5f,0.5f,0.5f}
    };
    const int faces[6][4]={{4,5,6,7},{1,0,3,2},{5,1,2,6},{0,4,7,3},{7,6,2,3},{0,1,5,4}};
    const Vec3 normals[6]={{0,0,1},{0,0,-1},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0}};
    for(int f=0;f<6;f++) {
        const int* q=faces[f];
        const Vec3& n=normals[f];
        triangle(out,p[q[0]],p[q[1]],p[q[2]],n,n,n,i);
        triangle(out,p[q[0]],p[q[2]],p[q[3]],n,n,n,i);
    }
}

inline Vec3 spherePoint(float latitude,float longitude) {
    const float y=std::cos(latitude),r=std::sin(latitude);
    return {r*std::cos(longitude),y,r*std::sin(longitude)};
}

inline void buildSphere(std::vector<Vertex>& out,const Instance& i) {
    constexpr int rings=8,sectors=16;
    constexpr float pi=3.14159265358979323846f;
    for(int y=0;y<rings;y++) for(int x=0;x<sectors;x++) {
        const float u0=pi*static_cast<float>(y)/rings;
        const float u1=pi*static_cast<float>(y+1)/rings;
        const float v0=2.0f*pi*static_cast<float>(x)/sectors;
        const float v1=2.0f*pi*static_cast<float>(x+1)/sectors;
        const Vec3 a=spherePoint(u0,v0),b=spherePoint(u1,v0);
        const Vec3 c=spherePoint(u1,v1),d=spherePoint(u0,v1);
        triangle(out,a,b,c,a,b,c,i);
        triangle(out,a,c,d,a,c,d,i);
    }
}

inline void buildCylinder(std::vector<Vertex>& out,const Instance& i) {
    constexpr int sectors=20;
    constexpr float pi=3.14159265358979323846f;
    for(int s=0;s<sectors;s++) {
        const float a=2.0f*pi*static_cast<float>(s)/sectors;
        const float b=2.0f*pi*static_cast<float>(s+1)/sectors;
        const Vec3 n0={std::cos(a),0.0f,std::sin(a)};
        const Vec3 n1={std::cos(b),0.0f,std::sin(b)};
        const Vec3 p0={n0[0]*0.5f,-0.5f,n0[2]*0.5f};
        const Vec3 p1={n1[0]*0.5f,-0.5f,n1[2]*0.5f};
        const Vec3 p2={n1[0]*0.5f,0.5f,n1[2]*0.5f};
        const Vec3 p3={n0[0]*0.5f,0.5f,n0[2]*0.5f};
        triangle(out,p0,p1,p2,n0,n1,n1,i);
        triangle(out,p0,p2,p3,n0,n1,n0,i);
        const Vec3 bottom={0.0f,-0.5f,0.0f},top={0.0f,0.5f,0.0f};
        triangle(out,bottom,p1,p0,{0,-1,0},{0,-1,0},{0,-1,0},i);
        triangle(out,top,p3,p2,{0,1,0},{0,1,0},{0,1,0},i);
    }
}

inline std::vector<Vertex> build(const float* packed,size_t valueCount,Bounds& bounds) {
    if(!packed||valueCount==0||valueCount%kStride!=0)
        throw std::runtime_error("Instance data must contain complete 15-float records");
    const size_t count=valueCount/kStride;
    if(count>kMaxInstances) throw std::runtime_error("Instance scene exceeds 512 instances");

    std::vector<Vertex> out;
    out.reserve(count*72);
    Vec3 minimum={1.0e30f,1.0e30f,1.0e30f};
    Vec3 maximum={-1.0e30f,-1.0e30f,-1.0e30f};
    for(size_t n=0;n<count;n++) {
        const float* d=packed+n*kStride;
        for(size_t k=0;k<kStride;k++)
            if(!std::isfinite(d[k])) throw std::runtime_error("Instance data contains a non-finite value");
        const int shape=static_cast<int>(std::lround(d[0]));
        if(shape<0||shape>2) throw std::runtime_error("Unsupported instance shape");
        Instance i{};
        i.shape=shape;
        i.position={d[1],d[2],d[3]};
        i.size={d[4],d[5],d[6]};
        i.rotation={d[7],d[8],d[9]};
        i.color={std::clamp(d[10],0.0f,1.0f),std::clamp(d[11],0.0f,1.0f),std::clamp(d[12],0.0f,1.0f)};
        i.roughness=std::clamp(d[13],0.045f,1.0f);
        i.metallic=std::clamp(d[14],0.0f,1.0f);
        if(i.size[0]<=0.0001f||i.size[1]<=0.0001f||i.size[2]<=0.0001f)
            throw std::runtime_error("Instance dimensions must be positive");
        if(shape==0) buildBlock(out,i);
        else if(shape==1) buildSphere(out,i);
        else buildCylinder(out,i);
    }
    if(out.empty()) throw std::runtime_error("Instance scene has no renderable geometry");
    for(const Vertex& v:out) for(int k=0;k<3;k++) {
        minimum[k]=std::min(minimum[k],v.p[k]);
        maximum[k]=std::max(maximum[k],v.p[k]);
    }
    for(int k=0;k<3;k++) bounds.center[k]=(minimum[k]+maximum[k])*0.5f;
    bounds.radius=1.0f;
    for(const Vertex& v:out) {
        const float x=v.p[0]-bounds.center[0],y=v.p[1]-bounds.center[1],z=v.p[2]-bounds.center[2];
        bounds.radius=std::max(bounds.radius,std::sqrt(x*x+y*y+z*z));
    }
    return out;
}
}
