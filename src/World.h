#pragma once
#include "Content.h"
#include "Ultra.h"
#include "Graphics.h"
#include "Instances.h"

#include "GameTypes.h"

#include <array>
#include <cstdint>

namespace median {

struct RoadView {
    double s = 0.0;
    float lateral = 0.0f;
    float yaw = 0.0f;
    float speed = 0.0f;
    float steer = 0.0f;
    bool cameraFx=true;
    unsigned disabledEffects{};
    bool instancing=true,pbr=true;
    void setEffects(unsigned mask) {
        disabledEffects=mask;
        pbr=!(mask&16u);instancing=!(mask&32u);
    }
    bool effect(unsigned bit) const {
        return quality>=Graphics::minimum(bit)&&!(disabledEffects&(1u<<bit));
    }
    float loadSide{},loadLong{},heave{};
    float impact = 0.0f;
    float dt = 1.0f / 60.0f;
    int camera = 0;
    int quality = 1;
    bool weather = true;
    bool menu = false;
    bool garage = false;
    bool showroom = false;
    float firstPersonFov = 72.0f;
    float offsetX{},offsetY{},orbitYaw{},orbitPitch{};
    float chaseFov = 58.0f;
    int viewportX{},viewportY{};
    int seats{1};
    const CarModel* car{};
    std::string studioPage;
    // Idle cinematic: blend weight 0..1 and time along the "idle" shot track.
    float studioIdle=0,studioIdleClock=0;
    // Optional absolute still-camera mount for offline scene captures.
    struct Capture {float side,height,ahead,yaw,pitch;} capture{};
    float studioClock{};
};

const char* districtName(double s);

// Camera state is small and independent of the GPU resources shared by every seat.
struct CameraState {
    bool cameraReady_ = false;
    double eyeX_ = 0;
    double eyeS_ = 0;
    double cameraOrigin_ = 0;
    double cameraOriginX_ = 0;
    float eyeY_ = 0;
    float chaseAngle_ = 0;
    float chaseAngularSpeed_ = 0;
    float chaseLateral_ = 0;
    float chaseSpeed_ = 0;
    float chaseLoad_ = 0;
    float neckSide_{},neckLong_{},neckLook_{},neckShock_{},neckSpeed_{};
    float yaw_ = 0;
    float pitch_ = 0;
    float roll_ = 0;
    float fov_ = 0;
    float time_ = 0;
    float night_ = 0;
    float rain_ = 0;
    double rainTravel_ = 0;
    double wiperPhase_ = 0;
    float washedArc_ = 0;
    float glassWet_=0;
    float cameraDistance_ = 6;
    float cameraFade_ = 0;
    float tangentX_ = 1;
    float tangentY_ = 1;
    float sideExpansion_ = 1;
    float verticalExpansion_ = 1;
    float visibleDepth_ = 1000;
    float sinYaw_ = 0, cosYaw_ = 1;
    float sinPitch_ = 0, cosPitch_ = 1;
    float sinRoll_ = 0, cosRoll_ = 1;
    int cameraIndex_ = 0;
    bool cameraInMenu_ = false;
};

class WorldRenderer : private CameraState {
public:
    struct StreetLight { float x,z,strength; bool cool; };
    StreetLight streetLight(double s,double origin) const;
    float eyeOffsetX()const{return float(eyeX_-cameraOriginX_);}
    float eyeOffsetZ()const{return float(cameraOrigin_-eyeS_);}
    float eyeHeight()const{return eyeY_;}
    Ultra ultra;
    Graphics graphics;
    void reflect(const RoadView&,const std::vector<Car>&,class Vehicles&,int viewerSeat=-1);
    void atmosphere(const RoadView&);
    std::array<std::array<float,4>,6> atmosphereLights(double s) const;
    Instances instances;
    WorldRenderer() = default;
    WorldRenderer(const WorldRenderer&) = delete;
    WorldRenderer& operator=(const WorldRenderer&) = delete;

    void draw(const RoadView& view, int width, int height);
    void precipitation(const RoadView& view,const std::vector<Car>& traffic,const Vehicles* vehicles=nullptr,Body body=Body::Coupe) const;
    float rainExposure(double s)const;
    double weatherClock() const {return rainTravel_;}
    void drawEffects(const RoadView& view, int width, int height) const;
    void useView(int seat) {
        if(currentView_==seat) return;
        views_[currentView_]=static_cast<const CameraState&>(*this);
        static_cast<CameraState&>(*this)=views_[seat];
        currentView_=seat;
    }
    void resetCamera() { cameraReady_ = false; }
    void release();

    bool studioActive=false;
    float night() const { return night_; }
    float rain() const { return rain_; }
    float cameraDistance() const { return cameraDistance_; }
    float verticalFov() const {return fov_;}
    int cameraIndex() const { return cameraIndex_; }
    bool visible(double s,float x,float y,float radius,float* u=nullptr,float* v=nullptr) const;

private:
    struct Sector {
        std::int64_t index = 0;
        unsigned list = 0;
        int detail = -1;
        bool instanced{};
        std::uint64_t stamp{};
    };

    StudioShot studioCamera(const RoadView& view);
    StudioShot studioPose_{},studioFrom_{};
    std::string studioLast_;
    float studioSince_=0;
    unsigned studioList_=0;
    double weatherTime_=0;
    std::map<Mesh,unsigned> layerLists_;
    std::map<std::string,unsigned> layerTextures_;
    void drawLayers(const RoadView& view);
    Mesh studioSource_;
    float studioLight_=-1;
    void updateCamera(const RoadView& view);
    void loadTextures(int quality);
    void drawSky(const RoadView& view) const;
    void drawLandmarks(double s, double originS, float distance, int quality);
    void drawLightPools(double s, double originS, float distance, int quality) const;
    void compileSector(Sector& sector, std::int64_t index, int quality);

    std::array<Sector, 64> sectors_{};
    unsigned skyTexture_=0;
    unsigned skyDayTexture_=0;
    void skyLife(float alpha)const;
    float starNight()const;
    bool skyChecked_=false;
    int skyFace_=0;
    void loadSky();
    void customSky(unsigned texture,int face,float alpha)const;
    unsigned asphalt_ = 0;
    unsigned glow_ = 0;
    unsigned clouds_ = 0;
    int textureQuality_ = -1;
    float anisotropy_ = 1;
    std::array<CameraState,5> views_{};
    int currentView_=0;
    std::uint64_t access_{};
};

} // namespace median
