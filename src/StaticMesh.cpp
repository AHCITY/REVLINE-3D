#include "StaticMesh.h"
#include <ufbx.h>
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#include <cmath>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <iomanip>

namespace median {
namespace {
void ensure(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
struct Geometry {
    std::ostringstream out;
    size_t count=0;
    Geometry(){out.imbue(std::locale::classic());out<<std::setprecision(9);}
    void vertex(double x,double y,double z){
        ensure(++count<=1500000&&std::abs(x)<=60&&std::abs(y)<=80&&std::abs(z)<=60,
               "Mesh exceeds 500000 triangles or world bounds. Export in metres.");
        out<<"v "<<x<<' '<<y<<' '<<z<<'\n';
        if(count%3==0)out<<"f -3 -2 -1\n";
    }
    void material(std::string s){
        bool glow=s.rfind("glow_",0)==0;
        auto rgb=glow?s.substr(5):s;
        if(s!="paint"&&s!="trim"&&(rgb.size()!=6||rgb.find_first_not_of("0123456789abcdefABCDEF")!=rgb.npos))s="paint";
        out<<"usemtl "<<s<<'\n';
    }
};
void fbx(Geometry& g,const std::string& bytes){
    ufbx_load_opts opts{};
    opts.file_format=UFBX_FILE_FORMAT_FBX;opts.load_external_files=false;
    opts.ignore_animation=true;opts.ignore_embedded=true;opts.node_depth_limit=64;
    opts.temp_allocator.memory_limit=64u<<20;opts.result_allocator.memory_limit=64u<<20;
    opts.target_axes=ufbx_axes_right_handed_y_up;opts.target_unit_meters=1;
    std::unique_ptr<ufbx_scene,decltype(&ufbx_free_scene)> scene(
        ufbx_load_memory(bytes.data(),bytes.size(),&opts,nullptr),ufbx_free_scene);
    ensure(scene&&scene->nodes.count<=4096,"Invalid or oversized FBX scene.");
    for(auto node:scene->nodes){
        auto m=node->mesh;if(!m)continue;
        ensure(m->vertex_position.exists&&m->num_triangles<=500000&&m->faces.count<=500000,"Invalid FBX geometry.");
        uint32_t indices[3*62];
        uint32_t last=UINT32_MAX;
        for(size_t i=0;i<m->faces.count;++i){
            auto face=m->faces.data[i];if(face.num_indices<3)continue;
            ensure(face.num_indices<=64,"Triangulate large FBX faces before import.");
            auto slot=i<m->face_material.count?m->face_material.data[i]:0u;
            if(slot!=last){
                auto mat=slot<node->materials.count?node->materials.data[slot]:nullptr;
                g.material(mat&&mat->name.length<=11?std::string(mat->name.data,mat->name.length):"paint");last=slot;
            }
            size_t n=ufbx_triangulate_face(indices,3*62,m,face);
            for(size_t j=0;j<n*3;++j){
                auto p=ufbx_transform_position(&node->geometry_to_world,ufbx_get_vertex_vec3(&m->vertex_position,indices[j]));
                g.vertex(p.x,p.y,p.z);
            }
        }
    }
}
void glb(Geometry& g,const std::string& bytes){
    cgltf_options opts{};opts.type=cgltf_file_type_glb;
    size_t budget=64u<<20;
    opts.memory.user_data=&budget;
    opts.memory.alloc_func=[](void* u,cgltf_size n)->void*{
        auto& left=*static_cast<size_t*>(u);if(n>left)return nullptr;left-=n;return std::malloc(n);
    };
    opts.memory.free_func=[](void*,void* p){std::free(p);};
    cgltf_data* raw=nullptr;
    ensure(cgltf_parse(&opts,bytes.data(),bytes.size(),&raw)==cgltf_result_success,"Cannot read GLB.");
    std::unique_ptr<cgltf_data,decltype(&cgltf_free)> d(raw,cgltf_free);
    ensure(d->buffers_count==1&&!d->buffers[0].uri&&d->bin&&d->buffers[0].size<=d->bin_size&&
           d->nodes_count<=4096&&!d->extensions_required_count,"Use a self-contained uncompressed GLB.");
    // Bind the embedded buffer only. Never resolve a file or network URI.
    d->buffers[0].data=const_cast<void*>(d->bin);
    for(size_t i=0;i<d->buffer_views_count;++i){
        auto& v=d->buffer_views[i];ensure(v.offset<=d->bin_size&&v.size<=d->bin_size-v.offset&&!v.has_meshopt_compression,"Invalid GLB buffer range.");
    }
    for(size_t i=0;i<d->accessors_count;++i){
        auto& a=d->accessors[i];ensure(!a.is_sparse&&a.buffer_view&&a.count<=1500000&&a.stride<=256&&a.offset<=a.buffer_view->size,"Unsupported GLB accessor.");
    }
    ensure(cgltf_validate(d.get())==cgltf_result_success,"Invalid GLB layout.");
    for(size_t i=0;i<d->nodes_count;++i){
        auto node=&d->nodes[i];if(!node->mesh)continue;
        float m[16];cgltf_node_transform_world(node,m);
        for(size_t j=0;j<node->mesh->primitives_count;++j){
            auto& p=node->mesh->primitives[j];
            auto a=cgltf_find_accessor(&p,cgltf_attribute_type_position,0);
            ensure(a&&a->type==cgltf_type_vec3&&a->component_type==cgltf_component_type_r_32f&&p.type==cgltf_primitive_type_triangles,"Export GLB triangle meshes with float positions.");
            auto n=p.indices?p.indices->count:a->count;
            ensure(n&&n%3==0,"Incomplete GLB triangles.");
            g.material(p.material&&p.material->name?p.material->name:"paint");
            for(size_t k=0;k<n;++k){
                auto idx=p.indices?cgltf_accessor_read_index(p.indices,k):k;
                float v[3];ensure(idx<a->count&&cgltf_accessor_read_float(a,idx,v,3),"Invalid GLB vertex.");
                auto coord=[&](int r){return m[r]*v[0]+m[r+4]*v[1]+m[r+8]*v[2]+m[r+12];};
                g.vertex(coord(0),coord(1),coord(2));
            }
        }
    }
}
}
std::string staticObject(const std::string& name,const std::string& bytes){
    Geometry g;
    if(name.substr(name.size()-4)==".fbx")fbx(g,bytes);else glb(g,bytes);
    ensure(g.count!=0,"Model contains no triangles.");return g.out.str();
}
}
