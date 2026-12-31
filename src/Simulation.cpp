#include "Simulation.h"
#include "Contact.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <ostream>

namespace median {
namespace {

constexpr float dt = static_cast<float>(kStep);
constexpr float minimumPassSpeed = 31.0f;
constexpr float minimumClosingSpeed = 4.0f;
constexpr float cleanClearance = 2.05f;
constexpr float closeClearance = 1.20f;
constexpr float razorClearance = 0.52f;

constexpr std::array<float, 6> redlineSpeed{17, 29, 40, 53, 67, 86};
constexpr std::array<float, 6> driveForce{7.0f, 7.9f, 7.5f, 6.7f, 5.9f, 5.45f};

constexpr std::array<float, 4> laneSpeeds{34.5f, 31.3f, 28.2f, 24.7f};

float unit(float v) { return std::clamp(v, 0.0f, 1.0f); }
float smooth(float t) { return t * t * t * (t * (t * 6 - 15) + 10); }

} // namespace

void Sim::reset(Mode selectedMode, std::uint32_t selectedSeed) {
    tuning_=content.player.tuning.resolve(content.tune);
    fit(content.player);
    trafficLimit_=trafficPerSeat;
    mode = selectedMode;
    seed = selectedSeed;
    player = {};
    transfer_=lateralLoad_=yawRate_=drive_=brakes_=0;
    player.x = laneX(2);
    player.speed = mode == Mode::Practice ? 25.0f : 28.5f;
    player.gear = 3;
    player.rpm = 5400;
    cars.clear();
    drivers_.clear();
    event = {};
    score = combo = bestCombo = passes = closePasses = razorPasses = impacts = 0;
    comboTime = elapsed = difficulty = density = 0;
    finished = crashed = false;
    ticks_ = 0;
    rng_ = seed ^ 0xA511E9B3u;
    if (rng_ == 0) rng_ = 1;
    nextCar_ = 1;
    laneVelocity_ = shiftTime_ = impactLock_ = 0;
    spawnTime_ = 0.45f;
    rearSpawnTime_ = 4.0f;
}

void Sim::start(Mode selectedMode, std::uint32_t selectedSeed) {
    reset(selectedMode,selectedSeed);
    cars.reserve(trafficPerSeat);
    drivers_.reserve(trafficPerSeat);

    constexpr std::array<double, 12> distances{68, 119, 156, 222, 273, 325, 385, 424, 478, 545, 609, 664};
    constexpr std::array<int, 4> firstLanes{3, 2, 0, 1};
    for (std::size_t i = 0; i < distances.size(); ++i) {
        if(traffic==0&&i%3==1)continue;
        int lane = i < firstLanes.size() ? firstLanes[i] : static_cast<int>(random() * kLaneCount);
        const double at=distances[i]+(random()-.5f)*12.;
        if(!spawn(at,lane)&&traffic==2){
            for(int n=1;n<kLaneCount;++n){
                lane=(lane+1)%kLaneCount;
                if(spawn(at,lane))break;
            }
        }
        if(traffic==2&&i>0){
            // Keep the first pass open. Stagger the following pairs and leave
            // two free lanes, using the normal occupancy checks for both cars.
            const int side=(lane+(i%3==0?1:2))%kLaneCount;
            spawn(distances[i]+9.+random()*12.,side);
        }
    }
}

float Sim::random() {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return static_cast<float>(rng_ >> 8) * (1.0f / 16777216.0f);
}

float Sim::multiplier() const {
    return 1.0f + 0.25f * std::min(16, std::max(0, combo - 1));
}

float Sim::remaining() const {
    return mode == Mode::Rush ? std::max(0.0f, content.timed.seconds - elapsed) : 0.0f;
}

void Sim::advanceClock() {
    ++ticks_;
    elapsed = static_cast<float>(static_cast<double>(ticks_) * kStep);
    const float distance = static_cast<float>(player.s);
    const float rushBias = mode == Mode::Rush ? 0.17f : 0.0f;
    difficulty = unit(rushBias + elapsed / 310.0f + distance / 29000.0f);
    float waves = 0.5f + 0.5f * std::sin(distance / 325.0f + static_cast<float>(seed % 23) * 0.19f);
    density = unit(0.22f + difficulty * 0.57f + waves * 0.20f);
    density=unit(density*content.density);
    if (mode == Mode::Practice) density = std::min(0.40f, density * 0.78f);
    if (comboTime > 0) {
        comboTime = std::max(0.0f, comboTime - dt);
        if (comboTime == 0) combo = 0;
    }
    impactLock_ = std::max(0.0f, impactLock_ - dt);
}

void Sim::step(const DriveInput& input) {
    if (finished) return;
    advanceClock();
    const Player before = player;
    updatePlayer(input);
    updateTraffic(Racers{{this},1});
    const bool contact=resolveTraffic(*this,0);
    scorePasses(before,*this,0,contact);
    updatePopulation();
    if (mode == Mode::Rush && (ticks_ >= content.timed.seconds*120 || (content.timed.goal&&score>=content.timed.goal))) finished = true;
}

void Sim::handling(bool classic,bool weather,int difficulty) {
    challenge_=difficulty==1?-1.f:difficulty==2?1.f:difficulty==3?content.challenge:0.f;
    if(classic!=classic_) {
        transfer_=lateralLoad_=yawRate_=brakes_=0;
        drive_=player.load;
        classic_=classic;
    }
    weather_=weather;
}

void Sim::updatePlayer(const DriveInput& input) {
    player.dynamic=!classic_;
    const bool clutch=input.manual&&input.clutch;
    if(clutch&&input.shift&&shiftTime_<=dt){
        int next=std::clamp(player.gear+input.shift,1,6);
        if(next!=player.gear&&(next>player.gear||player.speed<=redlineSpeed[next-1])){
            player.gear=next;shiftTime_=.12f;
        }
    }
    player.handTravel+=(float(input.handbrake)-player.handTravel)*dt*18;
    player.clutchPedal+=(float(clutch)-player.clutchPedal)*dt*22;
    player.brakePedal+=(unit(input.brake)-player.brakePedal)*dt*20;
    player.gasPedal+=(unit(input.throttle)-player.gasPedal)*dt*18;
    if(classic_) classicPlayer(input);
    else sportPlayer(input);
}

// The 1.2 controller stays independent of new assist and tuning behavior.
void Sim::classicPlayer(const DriveInput& input) {
    const float throttle = unit(input.throttle);
    const float brake = unit(input.brake);
    const float steer = std::clamp(input.steer, -1.0f, 1.0f);
    const float speed = player.speed;
    player.steer += (steer - player.steer) * (14.0f * dt);
    player.impact = std::max(0.0f, player.impact - dt * 2.4f);
    shiftTime_ = std::max(0.0f, shiftTime_ - dt);

    if (!input.manual&&shiftTime_ == 0) {
        const std::size_t gear = static_cast<std::size_t>(player.gear - 1);
        if (player.gear < 6 && speed > redlineSpeed[gear] * (0.87f + throttle * 0.07f)) {
            ++player.gear;
            shiftTime_ = 0.18f;
        } else if (player.gear > 1 && speed < redlineSpeed[gear - 1] * 0.72f) {
            --player.gear;
            shiftTime_ = 0.12f;
        }
    }
    const std::size_t gear = static_cast<std::size_t>(player.gear - 1);
    const float rpmTarget = input.manual&&input.clutch?1050.f+throttle*6500.f:std::clamp(1050.0f + speed * (6750.0f / redlineSpeed[gear]), 1050.0f, 7900.0f);
    player.rpm += (rpmTarget - player.rpm) * (12.5f * dt);
    player.load += (throttle - player.load) * (8.0f * dt);
    const float powerBand = (player.rpm - 5500.0f) / 3900.0f;
    const float torque = driveForce[gear] * (1.05f - 0.31f * unit(powerBand * powerBand));
    const float shiftTorque = 1.0f - 0.78f * unit(shiftTime_ / 0.18f);
    const float offRoadDrag = player.offRoad ? 3.7f + speed * 0.036f : 0.0f;
    const float braking = 13.4f * std::max(brake, input.handbrake ? 0.31f : 0.0f);
    const float acceleration = (input.manual&&(input.clutch||speed>=redlineSpeed[gear])?0.f:throttle) * torque * shiftTorque - braking - 0.31f
                             - 0.00072f * speed * speed - offRoadDrag;
    player.speed = std::clamp(speed + acceleration * dt, 0.0f, 87.0f);
    player.s += 0.5 * (speed + player.speed) * kStep;

    const float availableSpeed = unit(speed / 12.0f);
    const float wantedVelocity = (3.5f + 1.95f * unit(speed / 58.0f)) * availableSpeed * player.steer;
    const float lateralDemand = (wantedVelocity - laneVelocity_) * 6.7f;
    const float grip = (11.9f - 3.6f * brake - (input.handbrake ? 4.1f : 0.0f))
                     * (player.offRoad ? 0.68f : content.roadGrip);
    laneVelocity_ += std::clamp(lateralDemand, -grip, grip) * dt;
    if (speed < 0.1f) laneVelocity_ *= 1.0f - 12.0f * dt;
    const float localSlopeChange = static_cast<float>(roadSlope(player.s + 16) - roadSlope(player.s - 16));
    const float curveDrift = std::clamp(-localSlopeChange * speed * speed * 0.0085f, -0.8f, 0.8f);
    player.x += (laneVelocity_ + curveDrift) * dt;
    const float targetYaw = std::clamp(std::atan2(laneVelocity_, std::max(7.0f, speed)), -0.29f, 0.29f);
    player.yaw += (targetYaw - player.yaw) * (11.0f * dt);
    const float slipTarget = unit((std::abs(lateralDemand) / grip - 0.72f) * availableSpeed * 0.46f
                              + (input.handbrake ? 0.48f * availableSpeed : 0.0f));
    player.slip += (slipTarget - player.slip) * (8.3f * dt);
    player.offRoad = std::abs(player.x) + halfWidth_ > kRoadEdge;

    const float wall = kShoulderEdge - halfWidth_;
    if (std::abs(player.x) > wall) {
        float force = 0.105f + std::abs(laneVelocity_) * 0.018f + speed * 0.00155f;
        hit(force);
        player.x = std::copysign(wall - 0.02f, player.x);
        laneVelocity_ *= -0.38f;
        player.speed = std::max(0.0f, player.speed - 12.0f * dt);
    }
}

// Road-relative handling. The assist asks for a rate across the road, not a
// lane destination. Front/rear grip and yaw remain free to lag that request.
void Sim::sportPlayer(const DriveInput& input) {
    const auto& tune=tuning_;
    const float speed=player.speed, pace=unit(speed/75.f);
    // Gradually change combined traction and countersteer assistance at
    // speed. Low speed response and the legacy Sport preset stay intact.
    const float challenge=challenge_*unit((speed-12.f)/43.f);
    const float wet=weather_?content.condition(player.s,true):0.f;
    const float surface=(1-tune.wetLoss*wet)*(player.offRoad?.69f:content.roadGrip);
    const float steer=std::clamp(input.steer,-1.f,1.f);
    const float intent=input.analog ? steer*(.62f+.38f*std::abs(steer)) : steer;
    const float sensitivity=std::clamp(input.response,.6f,1.4f);
    const bool reversing=player.steer*intent<0;
    const bool relaxing=std::abs(intent)<std::abs(player.steer);
    const float rate=(reversing?15.f:relaxing?12.8f:8.7f-2.1f*pace)*sensitivity;
    const float step=std::clamp(intent-player.steer,-rate*dt,rate*dt);
    player.steer+=step;
    player.impact=std::max(0.f,player.impact-dt*2.4f);

    // Keep the gear ratios, shorten torque interruption under load and release
    // drive torque quickly when braking. Filtered pedals avoid binary tire load.
    brakes_+=(unit(input.brake)-brakes_)*dt*(input.brake>brakes_?32.f:23.f);
    drive_+=(unit(input.throttle)*(1-.92f*brakes_)-drive_)*dt*(input.throttle>drive_?20.f:32.f);
    shiftTime_=std::max(0.f,shiftTime_-dt);
    if(!input.manual&&shiftTime_==0) {
        const int i=player.gear-1;
        if(i<5&&speed>redlineSpeed[i]*(.87f+.075f*drive_)) {++player.gear; shiftTime_=.155f;}
        else if(i>0&&speed<redlineSpeed[i-1]*.72f) {--player.gear; shiftTime_=.125f;}
    }
    const int gear=player.gear-1;
    const float rpm=input.manual&&input.clutch?1050.f+drive_*6500.f:std::clamp(1050.f+speed*6750.f/redlineSpeed[gear],1050.f,7900.f);
    player.rpm+=(rpm-player.rpm)*(14.f*dt);
    player.load+=(drive_-player.load)*10*dt;
    const float band=(player.rpm-5500)/3900;
    const float thrust=input.manual&&(input.clutch||speed>=redlineSpeed[gear])?0.f:driveForce[gear]*(1.05f-.31f*unit(band*band))*drive_*tune.drive*
        (1-.72f*unit(shiftTime_/.155f));
    const float braking=13.4f*brakes_*tune.brake;
    const float hand=input.handbrake?unit(speed/6.f):0;
    // Fraction of static load moving to the front axle, with suspension lag.
    // 0.49 m effective CG height and 2.76 m wheelbase. Lateral load costs grip.
    const float front=.525f+transfer_;
    const float capacity=14.f*tune.grip*surface*(1-(.065f+.027f*challenge)*lateralLoad_);
    const float frontLimit=capacity*front;
    const float rearLimit=capacity*(1-front);
    const float fx=std::clamp(.32f*thrust-.645f*braking,-.936f*frontLimit,frontLimit);
    const float rx=std::clamp(.68f*thrust-.355f*braking-5.5f*hand,-.95f*rearLimit,rearLimit);
    const float resistance=.31f+.00072f*speed*speed*tune.drag+
        (player.offRoad?3.7f+speed*.036f:0)+.38f*(1-drive_)*unit(speed/10);
    player.speed=std::clamp(speed+(fx+rx-resistance)*dt,0.f,87.f);
    player.s+=.5*(speed+player.speed)*kStep;
    player.longitudinalG=(player.speed-speed)/(dt*9.81f);
    transfer_+=(std::clamp(-player.longitudinalG*(.49f+.045f*challenge)/2.76f,-.15f,.193f)-transfer_)*dt*9.f;

    // Smooth ellipse with a small assisted reserve so full braking still
    // leaves a useful steering response. Rear lock reduces yaw stability.
    const auto remainingGrip=[challenge](float force,float limit) {
        return limit*std::sqrt(std::max(0.f,1-(.90f+.055f*challenge)*(force/limit)*(force/limit)));
    };
    const float gf=remainingGrip(fx,frontLimit);
    const float gr=remainingGrip(rx,rearLimit)*(1-.66f*hand);
    // Extra damping only while the driver actively cancels sideways momentum.
    const float counter=unit(-laneVelocity_*intent/3.f)*(1-.6f*hand);
    const float grip=.95f*(gf+gr)*(1+(.24f-.10f*challenge)*counter)*(1-.04f*challenge);
    const float available=unit(speed/10.f);
    const float ceiling=4.28f+1.34f*unit(speed/46.f)-.64f*unit((speed-55.f)/32.f);
    const float wanted=player.steer*ceiling*available*tune.steering*(.74f+.26f*sensitivity);
    const float curvature=static_cast<float>((roadSlope(player.s+6)-roadSlope(player.s-6))/12);
    const float bend=std::clamp(curvature*speed*speed,-8.f,8.f);
    const bool catching=laneVelocity_*wanted<0||std::abs(wanted)<.05f;
    const float demand=(wanted-laneVelocity_)*(catching?10.8f:8.5f)*(1-.32f*hand)
                       +.28f*bend+intent*counter*(13.f-2.5f*challenge);
    const float lateral=grip*std::tanh(demand/grip);
    const float oldVelocity=laneVelocity_;
    laneVelocity_+=(lateral-.34f*bend)*dt;
    laneVelocity_=std::clamp(laneVelocity_,-player.speed*.62f,player.speed*.62f);
    player.x+=.5f*(oldVelocity+laneVelocity_)*dt;
    player.lateralG=std::clamp((lateral+.66f*bend)/9.81f,-1.6f,1.6f);
    lateralLoad_+=(unit(std::abs(player.lateralG)/1.3f)-lateralLoad_)*dt*10.f;

    // Slip changes the heading relative to the velocity vector. A damped
    // response lets the nose lead a cut and unwind without a snap on release.
    const float balance=(gf-gr)/(gf+gr);
    const float slipAngle=(.012f+.033f*balance+.078f*hand)*lateral/grip;
    const float heading=std::clamp(std::atan2(laneVelocity_,std::max(8.f,speed))+
        available*slipAngle,-.32f,.32f);
    const float omega=22.f-4.f*pace;
    yawRate_+=((heading-player.yaw)*omega*omega-(1.91f-.43f*hand)*omega*yawRate_)*dt;
    player.yaw+=yawRate_*dt;
    const float slip=available*unit((std::abs(lateral)/grip-.78f)*1.55f+.53f*hand+
                                 .18f*unit((std::abs(demand)/grip-1)*.55f));
    player.slip+=(slip-player.slip)*dt*10.f;
    if(player.speed<.05f) player.slip=laneVelocity_=yawRate_=player.yaw=0;
    const float wall=kShoulderEdge-halfWidth_;
    if(std::abs(player.x)>wall) {
        const float normal=std::copysign(1.f,player.x);
        hit(.105f+std::abs(laneVelocity_)*.018f+speed*.00155f);
        player.x=normal*(wall-.02f);
        laneVelocity_=-.27f*std::abs(laneVelocity_)*normal;
        yawRate_=-normal*.22f;
        player.speed=std::max(0.f,player.speed-12.f*dt);
    }
    player.offRoad=std::abs(player.x)+halfWidth_>kRoadEdge;
}

bool Sim::occupies(const Driver& driver, int lane) const {
    return driver.lane == lane || driver.targetLane == lane;
}

bool Sim::laneClear(std::size_t self, int lane,const Racers& racers) const {
    const Car& car = cars[self];
    for (std::size_t j = 0; j < cars.size(); ++j) {
        if (j == self || !occupies(drivers_[j], lane)) continue;
        const Car& other = cars[j];
        const double delta = other.s - car.s;
        const float closingSpeed = delta > 0 ? car.speed - other.speed : other.speed - car.speed;
        const float buffer = (delta > 0 ? 13.0f : 16.0f) + 2.25f * std::max(0.0f, closingSpeed);
        if (std::abs(delta) < car.halfLength + other.halfLength + buffer) return false;
    }
    for(int i=0;i<racers.count;++i) {
        const Player& human=racers.active[i]->player;
        if (std::abs(human.x - laneX(lane)) >= kLaneWidth * 0.8f && std::abs(human.x - car.x) >= kLaneWidth) continue;
        const double delta = human.s - car.s;
        const float closingSpeed = delta > 0 ? car.speed - human.speed : human.speed - car.speed;
        if (std::abs(delta) < 39.0f + 2.35f * std::max(0.0f, closingSpeed)) return false;
    }
    return true;
}

bool Sim::spawn(double s, int lane) {
    if (cars.size() >= trafficLimit_) return false;
    for (std::size_t i = 0; i < cars.size(); ++i) {
        if (occupies(drivers_[i], lane) && std::abs(cars[i].s - s) < 33.0) return false;
    }

    const float shape = random();
    Body body = Body::Sedan;
    if (shape < 0.16f) body = Body::Coupe;
    else if (shape < 0.48f) body = Body::Sedan;
    else if (shape < 0.68f) body = Body::Hatch;
    else if (shape < 0.83f) body = Body::SUV;
    else if (shape < 0.94f || lane == 0) body = Body::Van;
    else body = Body::BoxTruck;
    const auto shapeIndex = static_cast<std::size_t>(body);
    float cruise = laneSpeeds[static_cast<std::size_t>(lane)] + (random() - 0.5f) * 10.4f * content.speedSpread;
    if (body == Body::Van || body == Body::BoxTruck) cruise -= body == Body::BoxTruck ? 4.7f : 1.5f;

    Car car;
    car.s = s;
    car.previousS = s;
    car.x = laneX(lane);
    cruise*=content.cruise;
    car.speed = cruise * (0.93f + 0.09f * random());
    car.halfWidth = vehicleWidths[shapeIndex];
    car.halfLength = vehicleLengths[shapeIndex];
    const auto& model=content.traffic[shapeIndex];
    if(model.body) { car.halfWidth=model.halfWidth; car.halfLength=model.halfLength; }
    car.body = body;
    car.paint = static_cast<int>(random() * kPaintCount);
    car.id = nextCar_++;
    Driver driver;
    driver.lane = driver.targetLane = lane;
    driver.cruise = cruise;
    driver.thinkTime = 2.0f + random() * 12.0f;
    car.previousX = car.x;
    cars.push_back(car);
    drivers_.push_back(driver);
    return true;
}

void Sim::updateTraffic(const Racers& racers) {
    for(auto& car:cars) {
        car.previousS=car.s;
        car.previousX=car.x;
        car.previousYaw=car.yaw;
        car.signalTime=elapsed;
    }
    std::array<float, trafficPerSeat * 4> goals;
    for (std::size_t i = 0; i < cars.size(); ++i) {
        Car& car = cars[i];
        Driver& driver = drivers_[i];
        if (driver.signalTime > 0) {
            driver.signalTime = std::max(0.0f, driver.signalTime - dt);
            if (driver.signalTime == 0 && !laneClear(i, driver.targetLane,racers)) {
                driver.targetLane = driver.lane;
                car.signal = 0;
            }
        } else if (driver.lane != driver.targetLane) {
            driver.mergeTime += dt;
            const float progress = unit(driver.mergeTime / driver.mergeLength);
            const float sign = static_cast<float>(driver.targetLane - driver.lane);
            car.x = laneX(driver.lane) + sign * kLaneWidth * smooth(progress);
            const float tangent = 30 * progress * progress * (1.0f - progress) * (1.0f - progress);
            car.yaw = std::atan2(sign * kLaneWidth * tangent / driver.mergeLength, car.speed);
            if (progress >= 1) {
                driver.lane = driver.targetLane;
                car.signal = 0;
                car.yaw = 0;
            }
        }

        float goal = driver.cruise;
        for (std::size_t j = 0; j < cars.size(); ++j) {
            if (j == i) continue;
            const Car& other = cars[j];
            const double delta = other.s - car.s;
            if (delta <= 0 || delta > 115) continue;
            if (!occupies(drivers_[j], driver.lane) && !occupies(drivers_[j], driver.targetLane)) continue;
            const float gap = static_cast<float>(delta) - car.halfLength - other.halfLength;
            const float follow = (0.70f + .02f * (car.id%6) - 0.15f * difficulty) * car.speed * content.headwayScale + 4.0f;
            goal = std::min(goal, other.speed + (gap - follow) * 0.55f);
        }
        for(int j=0;j<racers.count;++j) {
            const auto& racer=*racers.active[j];
            const auto& human=racer.player;
            const double delta=human.s-car.s;
            const float width=racer.halfWidth_+car.halfWidth+.08f;
            if (delta<=0 || delta>=100 || std::abs(human.x-car.x)>=width) continue;
            const float gap=static_cast<float>(delta)-car.halfLength-racer.halfLength_;
            if (human.speed < car.speed + 3.0f)
                goal=std::min(goal,human.speed+(gap-5.0f-.76f*car.speed)*.72f);
        }
        goals[i] = std::max(0.0f, goal);

        driver.thinkTime -= dt;
        if (driver.thinkTime > 0 || driver.targetLane != driver.lane) continue;
        const bool blocked = goal < driver.cruise - 2.2f;
        driver.thinkTime = blocked ? 1.4f + random() * 2.7f : 4.0f + random() * 9.0f;
        if (!blocked && (content.laneActivity==0 || random() > (0.19f + difficulty * 0.20f)*content.laneActivity)) continue;

        const int prefer = blocked ? -1 : (random() > 0.62f ? -1 : 1);
        for (int direction : {prefer, -prefer}) {
            const int lane = driver.lane + direction;
            if (lane < 0 || lane >= kLaneCount || !laneClear(i, lane,racers)) continue;
            if (lane == 0 && (car.body == Body::BoxTruck || car.body == Body::Van)) continue;
            driver.targetLane = lane;
            driver.mergeTime = 0;
            driver.mergeLength = 1.7f + random() * 0.85f;
            driver.signalTime = 0.8f + random() * 0.4f;
            driver.thinkTime = 5.4f + random() * 7.4f;
            car.signal = direction;
            break;
        }
    }

    for (std::size_t i = 0; i < cars.size(); ++i) {
        Car& car = cars[i];
        const float acceleration = std::clamp((goals[i] - car.speed) * 1.9f, -8.2f, 2.25f);
        car.braking = acceleration < -1.05f;
        car.speed = std::max(0.0f, car.speed + acceleration * dt);
        car.s += car.speed * kStep;
    }
}

void Sim::updatePopulation() {
    int ahead = 0;
    int behind = 0;
    for (std::size_t i = 0; i < cars.size();) {
        const double delta = cars[i].s - player.s;
        if (delta < -132.0 || delta > 1050.0) {
            cars[i] = cars.back();
            drivers_[i] = drivers_.back();
            cars.pop_back();
            drivers_.pop_back();
            continue;
        }
        if(delta<0) ++behind;
        else if(delta<760) ++ahead;
        ++i;
    }

    spawnTime_ -= dt;
    rearSpawnTime_ -= dt;
    const int target = populationTarget();
    if (spawnTime_ <= 0 && ahead < target) {
        int firstLane = static_cast<int>(random() * kLaneCount);
        const double at = player.s + 620.0 + random() * 77.0;
        for (int lane = 0; lane < kLaneCount; ++lane) {
            if (spawn(at, (firstLane + lane) % kLaneCount)) break;
        }
        spawnTime_ = spawnDelay(random());
    }
    if (rearSpawnTime_ <= 0 && behind < 4 && player.speed < 32.0f) {
        spawn(player.s - 114.0 - 13.0 * random(), static_cast<int>(random() * kLaneCount));
        rearSpawnTime_ = 2.8f + random() * 3.3f;
    }
}

void Sim::hit(float force) {
    combo = 0;
    comboTime = 0;
    if (impactLock_ > 0) return;
    impactLock_ = 1.05f;
    ++impacts;
    player.impact = std::clamp(force * 1.65f, 0.24f, 1.0f);
    if (mode == Mode::Practice) return;
    player.integrity = std::max(0.0f, player.integrity - force);
    if (player.integrity == 0) finished = crashed = true;
}

bool Sim::resolveTraffic(Sim& world,int seat,bool project) {
    bool contact=false;
    const auto& traffic=world.cars;
    for (std::size_t i = 0; i < traffic.size(); ++i) {
        const Car& car = traffic[i];
        const Footprint self{player.s,player.x,player.yaw,halfWidth_,halfLength_,noseInset_,tailInset_};
        const Footprint other=trafficContact(car);
        const float length=self.spanTo(other);
        const float width=other.width+halfWidth_;
        const double delta = player.s - car.s;
        const float cross = player.x - car.x;
        auto& driver=world.drivers_[i].pass[seat];
        // Hysteresis separates one sustained push from a genuinely new impact.
        if(std::abs(delta)>length+.85f||std::abs(cross)>width+.32f) driver.touching=false;
        if (std::abs(delta) >= length || std::abs(cross) >= width) continue;
        // Once a pair hits, finish this tick's pileup correction to the normal
        // separation margin even if an earlier iteration has cleared the paint.
        if(!(project&&driver.touching&&driver.contactTick==world.ticks_)&&
           !bumperContact(self,other))continue;
        contact = true;
        const bool firstContact=!driver.touching;
        driver.touching=true;
        driver.contactTick=world.ticks_;
        const bool correction=project&&!firstContact;
        driver.contacted = true;
        const float closingSpeed = std::abs(player.speed - car.speed);
        const float force = std::clamp(0.16f + closingSpeed * 0.012f + std::abs(laneVelocity_) * 0.014f, 0.17f, 0.72f);
        if(firstContact||(classic_&&!correction)) hit(force);
        else {combo=0; comboTime=0;}
        if (std::abs(delta) / length > std::abs(cross) / width) {
            player.s = car.s + std::copysign(length + 0.035f, delta);
            if(correction) continue;
            if (delta < 0) player.speed = (!classic_&&!firstContact)?
                std::min(player.speed,car.speed):std::min(player.speed*.84f,car.speed);
            else player.speed = std::max(player.speed, car.speed * 0.88f);
            laneVelocity_ *= 0.66f;
        } else {
            const float sign = cross >= 0.0f ? 1.0f : -1.0f;
            const float wall = kShoulderEdge - halfWidth_;
            player.x = std::clamp(car.x + sign * (width + 0.025f), -wall, wall);
            if(correction) continue;
            if(!classic_) {
                const float sideSpeed=std::abs(laneVelocity_);
                laneVelocity_=sign*std::clamp(.6f+.32f*sideSpeed,.65f,2.1f);
                yawRate_+=sign*.24f*std::clamp(static_cast<float>(delta)/length,-1.f,1.f);
                if(!firstContact) continue;
            } else laneVelocity_ = sign * 0.92f;
            player.speed *= 0.94f;
        }
    }
    return contact;
}

void Sim::scorePasses(const Player& before,Sim& world,int seat,bool contact) {
    const auto& traffic=world.cars;
    player.offRoad = std::abs(player.x) + halfWidth_ > kRoadEdge;

    for (std::size_t i = 0; i < traffic.size(); ++i) {
        const Car& car = traffic[i];
        Pass& driver = world.drivers_[i].pass[seat];
        if (driver.passed) continue;
        const double delta = player.s - car.s;
        const Footprint self{player.s,player.x,player.yaw,halfWidth_,halfLength_,noseInset_,tailInset_};
        const Footprint other=trafficContact(car);
        const double span=self.spanTo(other);
        if (delta <= -span) {
            driver.approached = true;
            driver.clearance = 100.0f;
            driver.invalidPass = false;
            continue;
        }
        if (!driver.approached) continue;
        if (delta < span) {
            const float clearance = std::abs(player.x - car.x) - other.width - halfWidth_;
            driver.clearance = std::min(driver.clearance, clearance);
            driver.invalidPass |= player.offRoad || before.offRoad || contact;
            continue;
        }

        driver.passed = true;
        if (driver.invalidPass || driver.contacted || player.offRoad || contact || crashed) continue;
        const bool custom=mode==Mode::Rush&&content.timed.custom();
        const float threshold=custom?content.timed.minimumSpeed:minimumPassSpeed;
        if (player.speed < threshold || player.speed - car.speed < minimumClosingSpeed) continue;
        if (driver.clearance > cleanClearance || driver.clearance <= 0.0f) continue;
        const bool isRazor = driver.clearance <= razorClearance;
        const bool isClose = driver.clearance <= closeClearance;
        ++passes;
        if (isClose) ++closePasses;
        if (isRazor) ++razorPasses;
        bestCombo = std::max(bestCombo, ++combo);
        comboTime = comboWindow;
        const int base = custom?(isRazor?content.timed.razor:isClose?content.timed.close:content.timed.clean)
                               :(isRazor ? 290 : isClose ? 155 : 70);
        const float speedBonus = 1.0f + unit((player.speed - threshold) / 54.0f) * 0.88f;
        const int points = static_cast<int>(std::round(base * speedBonus * multiplier()));
        score += points;
        event = {event.id + 1, points, isRazor ? PassGrade::Razor : isClose ? PassGrade::Close : PassGrade::Clean,
                 driver.clearance};
    }
}

bool Sim::verify(std::ostream& report) {
    int failures = 0;
    const auto check = [&](bool pass, const char* name) {
        report << (pass ? "PASS  " : "FAIL  ") << name << '\n';
        if (!pass) ++failures;
    };

    const auto sweep=[](int hold,float input,float response,bool brake,bool damp,bool classic=false,int level=0) {
        Sim car; car.start(Mode::Practice,1);
        car.handling(classic,damp,level);
        car.player.x=0;
        car.player.speed=50;
        car.player.s=5740;
        for(int i=0;i<std::abs(hold);++i) car.updatePlayer({0,brake?1.f:0.f,input,false,response});
        const float turn=car.player.x;
        if(hold<0) for(int i=0;i<-hold;++i) car.updatePlayer({0,0,-input,false,response});
        for(int i=0;i<120;++i) car.updatePlayer({});
        return std::array<float,4>{turn,car.player.x,car.player.yaw,car.player.slip};
    };
    const auto easy=sweep(45,1,1,true,false,false,1);
    const auto medium=sweep(45,1,1,true,false);
    const auto hard=sweep(45,1,1,true,false,false,2);
    check(easy[0]>medium[0]&&medium[0]>hard[0]&&hard[0]>0&&std::abs(hard[2])<.04f,
          "High speed braking progressively consumes cornering grip");
    const auto tap=sweep(12,1,1,false,false);
    const auto change=sweep(78,1,1,false,false);
    const auto reversal=sweep(-78,1,1,false,false);
    check(tap[1]>.12f&&tap[1]<.42f&&std::abs(tap[2])<.01f,"Sport tap settles without sustained yaw");
    check(change[1]>3.f&&change[1]<3.95f&&std::abs(change[2])<.01f,"Sport 650 ms hold moves about one lane");
    check(reversal[1]<2.3f&&reversal[1]>0&&reversal[3]<.005f,"Sport countersteer arrests drift and restores grip");
    check(sweep(45,1,1,true,false)[0]<sweep(45,1,1,false,false)[0]&&
          sweep(45,1,1,false,true)[0]<sweep(45,1,1,false,false)[0],"Sport braking and wet pavement reduce lateral grip");
    check(sweep(12,1,1.35f,false,false)[1]>sweep(12,1,.65f,false,false)[1],"Sport keyboard sensitivity affects short inputs above and below 50");
    report<<"Sport at 50 m/s, tap "<<tap[1]<<" m, 650 ms "<<change[1]<<" m, reversal "<<reversal[1]<<" m.\n";
    Sim sim;
    sim.handling(true,true);
    sim.start(Mode::Practice,20261211);
    for(int i=0;i<300;++i) { DriveInput u{.7f,0,i<65?1.f:0.f,false}; sim.updatePlayer(u); }
    const auto legacy=sim.player;
    sim.start(Mode::Practice,20261211);
    for(int i=0;i<300;++i) { DriveInput u{.7f,0,i<65?1.f:0.f,false}; sim.classicPlayer(u); }
    check(sim.player.s==legacy.s&&sim.player.x==legacy.x&&sim.player.yaw==legacy.yaw,"Classic dispatch preserves 1.2 trajectory");
    sim.handling(false,true);
    sim.start(Mode::Flow, 20261211);
    for (int step = 0; step < 22 * 120; ++step) {
        const float correction = std::clamp((laneX(2) - sim.player.x) * 0.55f, -1.0f, 1.0f);
        sim.updatePlayer({1, 0, correction, false});
    }
    check(sim.player.speed > 67.0f && sim.player.gear >= 5 && sim.player.rpm > 4900.0f,
          "Full throttle climbs through the automatic transmission");
    const float priorX = sim.player.x;
    for (int step = 0; step < 105; ++step) sim.updatePlayer({1, 0, -0.91f, false});
    check(priorX - sim.player.x > 2.0f && priorX - sim.player.x < 4.2f && sim.player.yaw < 0,
          "High-speed steering builds lateral grip and crosses a lane predictably");
    for (int step = 0; step < 8 * 120; ++step) sim.updatePlayer({0, 1, 0, false});
    check(sim.player.speed < 0.1f && sim.player.gear == 1, "Full brakes stop the car and the gearbox downshifts");

    for(bool legacy:{false,true}){
        Sim test;test.start(Mode::Practice,42);test.classic_=legacy;
        DriveInput manual;manual.manual=true;manual.shift=1;
        test.updatePlayer(manual);check(test.player.gear==3,"Manual shift needs clutch");
        manual.clutch=true;test.updatePlayer(manual);manual.shift=0;
        for(int n=0;n<40;++n)test.updatePlayer(manual);
        check(test.player.gear==4&&test.player.clutchPedal>.9f,"Manual upshift and pedal travel");
        manual.shift=-1;test.updatePlayer(manual);check(test.player.gear==3,"Manual downshift");
    }
    const auto setPass = [&](float playerX, float trafficX) {
        sim.start(Mode::Flow, 29);
        sim.cars.clear();
        sim.drivers_.clear();
        sim.spawn(6.0, 2);
        sim.cars.front().x = trafficX;
        sim.cars.front().speed = sim.drivers_.front().cruise = 24.0f;
        sim.drivers_.front().thinkTime = 60;
        sim.player.x = playerX;
        sim.player.speed = 52.0f;
    };

    // Place silhouettes on parallel world axes to test both corners independently of curve.
    for(float side:{-1.f,1.f}) {
        Footprint rear{0,0,-roadHeading(0),.94f,2.22f};
        Footprint lead{4.32,side*1.79f-float(roadCenter(4.32)-roadCenter(0)),-roadHeading(4.32),.94f,2.22f};
        check(!bumperContact(rear,lead)&&!bumperContact(lead,rear),"Tapered bumper clears near pass");
        lead.x-=side*.48f;
        check(bumperContact(rear,lead)&&bumperContact(lead,rear),"Real bumper overlap registers");
        rear.yaw-=side*.3f;
        check(!bumperContact(rear,lead),"Steering away clears the nose");
    }
    setPass(0,1.79f);
    sim.halfWidth_=sim.cars.front().halfWidth=.94f;
    sim.halfLength_=sim.cars.front().halfLength=2.22f;
    sim.cars.front().s=4.32;
    check(!sim.resolveTraffic(sim,0)&&sim.impacts==0,"No phantom front-quarter hit during overtake");
    sim.cars.front().s=3.72;
    check(sim.resolveTraffic(sim,0)&&sim.impacts==1,"Deeper fender contact still damages the car");
    setPass(0, 2.25f);
    for (int step = 0; step < 66; ++step) sim.step({1, 0, 0, false});
    check(sim.score > 290 && sim.passes == 1 && sim.closePasses == 1 && sim.razorPasses == 1
          && sim.event.grade == PassGrade::Razor && sim.impacts == 0, "Razor award uses the clear side-to-side gap");
    const int award = sim.score;
    sim.player.s = sim.cars.front().s - 6.0;
    for (int step = 0; step < 66; ++step) sim.step({1, 0, 0, false});
    check(sim.passes == 1 && sim.score == award, "The same traffic car awards once");
    const Car referenceTraffic = sim.cars.front();
    sim.cars.clear();
    sim.drivers_.clear();
    sim.spawn(sim.player.s + 6.0, 2);
    sim.cars.front().x = referenceTraffic.x;
    sim.cars.front().halfWidth = referenceTraffic.halfWidth;
    sim.cars.front().speed = sim.drivers_.front().cruise = referenceTraffic.speed;
    sim.drivers_.front().thinkTime = 60;
    for (int step = 0; step < 66; ++step) sim.step({1, 0, 0, false});
    check(sim.event.id == 2 && sim.combo == 2 && sim.multiplier() == 1.25f && sim.event.points > award,
          "Two distinct passes within the combo window multiply the second award");
    for (int step = 0; step < 7 * 120; ++step) {
        sim.step({0, 0, std::clamp(-sim.player.x * 0.6f, -1.0f, 1.0f), false});
    }
    check(sim.combo == 0 && sim.comboTime == 0 && sim.bestCombo >= 1, "Combo expires while its recorded peak is retained");

    setPass(7.3f, 5.25f);
    for (int step = 0; step < 65; ++step) sim.step({1, 0, 0, false});
    check(sim.score == 0 && sim.impacts == 0 && sim.player.offRoad, "Shoulder passes do not score");
    setPass(laneX(2), laneX(2));
    for (int step = 0; step < 55; ++step) sim.step({1, 0, 0, false});
    check(sim.score == 0 && sim.impacts == 1 && sim.player.integrity < 1 && sim.player.speed < 32,
          "Contact breaks scoring, reduces integrity, and scrubs speed");
    for(int n=0;n<440;++n) sim.step({1,0,0,false});
    check(sim.impacts==1&&!sim.finished,"Sustained bumper contact does not repeatedly consume integrity");
    sim.player.s = sim.cars.front().s - sim.cars.front().halfLength - sim.halfLength_ - 3.0;
    sim.player.speed = 52.0f;
    sim.player.x = sim.cars.front().x - (sim.cars.front().halfWidth + sim.halfWidth_ + 0.35f);
    for (int step = 0; step < 100; ++step) sim.step({1, 0, 0, false});
    check(sim.score == 0 && sim.passes == 0 && sim.drivers_.front().pass[0].passed,
          "Rear-ending a traffic car disqualifies it from a follow-up award");
    sim.impactLock_ = 0.5f;
    const float integrity = sim.player.integrity;
    sim.combo = 2;
    sim.comboTime = 4.0f;
    sim.hit(0.4f);
    check(sim.combo == 0 && sim.comboTime == 0 && sim.player.integrity == integrity,
          "A hit during damage cooldown still breaks a new chain");
    sim.impactLock_ = 0;
    sim.hit(1.0f);
    check(sim.finished && sim.crashed, "Zero integrity ends a scored run");
    std::array<size_t,3> initial{};
    for(int preset=0;preset<3;++preset) {
        sim.traffic=preset;
        sim.start(Mode::Flow,42);
        initial[preset]=sim.cars.size();
        bool safe=true;
        for(size_t i=0;i<sim.cars.size();++i)for(size_t j=0;j<i;++j)
            safe&=std::abs(sim.cars[i].x-sim.cars[j].x)>2.8f||std::abs(sim.cars[i].s-sim.cars[j].s)>=33;
        check(safe,"Spawn grid keeps cars separated");
        for(int frame=0;frame<2400;++frame){
            sim.step({});
            safe&=sim.cars.size()<=trafficPerSeat;
        }
        check(safe,"Traffic density stays within the per-view budget");
    }
    check(initial[0]<initial[1]&&initial[1]<initial[2],"Density changes the starting grid");
    check(initial[2]>=20&&sim.populationTarget()>=22&&sim.populationTarget()<=37,
          "Dense opens with staggered traffic and keeps headroom for rear spawns");
    sim.traffic=1;
    sim.start(Mode::Practice, 12);
    sim.hit(1.0f);
    check(sim.impacts == 1 && !sim.finished && sim.player.integrity == 1, "Practice keeps driving after a crash");

    Sim repeat;
    sim.start(Mode::Rush, 1405);
    repeat.start(Mode::Rush, 1405);
    for (int step = 0; step < 1800; ++step) {
        const DriveInput pedal{0, 1, 0, false};
        sim.step(pedal);
        repeat.step(pedal);
    }
    bool reproducible = sim.player.s == repeat.player.s && sim.cars.size() == repeat.cars.size();
    for (std::size_t i = 0; reproducible && i < sim.cars.size(); ++i) {
        reproducible = sim.cars[i].s == repeat.cars[i].s && sim.cars[i].x == repeat.cars[i].x;
    }
    check(reproducible, "A seed reproduces initial traffic and subsequent AI decisions");
    for (int step = 1800; step < 10802; ++step) sim.step({0, 1, 0, false});
    check(sim.finished && !sim.crashed && sim.elapsed == rushLength && sim.remaining() == 0,
          "Rush stops exactly at 90 seconds");

    sim.start(Mode::Practice, 29681);
    std::size_t maximumPopulation = 0;
    int signals = 0;
    bool validTraffic = true;
    for (int step = 0; step < 155 * 120; ++step) {
        const float wantedX = laneX((step / (120 * 7)) % kLaneCount);
        const float correction = std::clamp((wantedX - sim.player.x) * 0.68f, -1.0f, 1.0f);
        sim.step({1, 0, correction, false});
        maximumPopulation = std::max(maximumPopulation, sim.cars.size());
        for (std::size_t i = 0; i < sim.cars.size(); ++i) {
            const auto& car = sim.cars[i];
            if (car.signal) ++signals;
            validTraffic = validTraffic && std::isfinite(car.s) && car.x >= laneX(0) - 0.001f
                           && car.x <= laneX(3) + 0.001f && car.speed >= 0 && car.speed < 50;
            for (std::size_t j = i + 1; j < sim.cars.size(); ++j) {
                const auto& neighbor = sim.cars[j];
                validTraffic = validTraffic
                    && (std::abs(car.s - neighbor.s) >= car.halfLength + neighbor.halfLength - 0.1f
                        || std::abs(car.x - neighbor.x) >= car.halfWidth + neighbor.halfWidth - 0.1f);
            }
        }
    }
    check(!sim.finished && sim.player.s > 5200 && sim.difficulty > 0.55f && signals > 50
          && maximumPopulation <= trafficPerSeat && maximumPopulation >= 14 && validTraffic,
          "Long run streams bounded traffic, signals lane changes, and progresses difficulty");
    report << "Long-run distance " << sim.player.s << " m, peak live traffic " << maximumPopulation
           << ", recorded passes " << sim.passes << ".\n";
    return failures == 0;
}

} // namespace median
