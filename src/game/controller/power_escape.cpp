#include "power_escape.h"
#include "engine/ui/display.h"
#include "engine/ui/text.h"
#include "game/i18n/language.h"
#include "game/view/defeat_shot.h"

namespace {
constexpr float machineTime=12.f;
constexpr float glimpseW=192,glimpseH=112;
// Each bay has two rows of twelve MCP frames. Follow the top row of
// the factory from left to right and the lower row back to the left.
struct LiftingTest {
    const char* name;
    Sound attempt;
    bool passed;
};
constexpr LiftingTest benches[]{
    {"BLUMENHELD",Sound::Grasp,true}, {"KNICKZANGE",Sound::Servo,false},
    {"ELEKTROBIENE",Sound::Discharge,true}, {"BRUMMFELS",Sound::Engine,true},
    {"DAMPFLIBELLE",Sound::Steam,true}, {"GLASQUALLE",Sound::Grasp,false},
    {"DUNKLER MARSCHALL",Sound::Memory,true}, {"ZUNDERHUT",Sound::Servo,false}
};
constexpr int bayFrames=24, bayFrameMs=150, approachMs=800, bayMs=approachMs+bayFrames*bayFrameMs;
constexpr int lineupMs=3000, resultMs=lineupMs+int(std::size(benches))*bayMs, tankMs=resultMs+3800;
constexpr int liftStart(int i) { return lineupMs+i*bayMs+approachMs; }
int currentBay(int ms) {
    return ms<lineupMs || ms>=resultMs ? -1 : (ms-lineupMs)/bayMs;
}

// The original assembly of the bee has been replaced by the opening trial.
// The last cut still runs at different speeds as the shutters close.
struct Memory {
    int first, duration, frameMs, cueMs;
    Sound sound;
    const char *title, *line;
    int frame(float elapsed) const {
        const int ms=std::min(int(std::lround(elapsed*1000)),duration-1);
        if (frameMs) return first+ms/frameMs;
        if (ms<600) return first+ms/60;
        if (ms<1600) return first+10+(ms-600)/100;
        return first+20+(ms-1600)/280;
    }
};
constexpr Memory memories[]{
    {0,4400,200,2200,Sound::Steam,"DER DAMPF","IM DAMPF SCHRAUBTE SICH JEMAND FLUEGEL AN."},
    {22,4000,200,1000,Sound::Memory,"DER SCHATTEN","HINTER DEM LETZTEN GLAS SAH ICH ZWEI AUGEN. SIE SUCHTEN MICH."},
    {42,5000,100,0,Sound::Lift,"DURCH DAS GLAS","FUER EINEN AUGENBLICK KONNTEN WIR EINANDER SEHEN."},
    {92,4400,0,120,Sound::Hammer,"DAS ZEICHEN","NEIN. UND DU MICH?"}
};
constexpr int lastMemory=int(std::size(memories))-1;
// Hold the last frame of each trial long enough to read the thought.
constexpr int trialFrames=30, trialMs=200;
struct TrainingLine { const char *before, *after, *thought; int holdMs; };
constexpr TrainingLine trainingLines[]{
    {"DER MIT DEM HELM REICHTE MIR DIE HAND.",
     "WENN KEINER ZUSCHLUG, BEKAMEN BEIDE EIN KREUZ.",
     "FUER MICH WAERE ES DAS DRITTE GEWESEN.",3500},
    {"ICH WOLLTE SEINE HAND NEHMEN.",
     "ICH SCHLUG ZU. SEIN ERSTES KREUZ. MEIN LICHT WURDE GRUEN.",
     "SEITDEM DENKE ICH NUR EINS. SCHLAG ZUERST ZU, SONST BIST DU DER NAECHSTE.",5000}
};
// Frame 39 is the empty chamber. At eight seconds the encounter takes
// over both the flower and the specimen on the right, in deck coordinates.
constexpr int poses[]{0,650,1100,1350,1600,2000,2500,2850,3200,3300,3400,3500,3600,
    3700,3800,3900,4000,4100,4200,4350,4750,5150,5400,5600,5850,6100,6450,6650,6850,
    7400};
constexpr int meeting[]{8000,8450,8700,9000,9150,9300,9450,9600,9750,9900,10050,10200,10350,10500,
    10650,10800,10950,11100,11250,11450,11850,12100,12400,12750,13350,13700,14200,14650,
    14900,15250,15550,15650,15750,15850,15950,16050,16150,16250,16350,16450,16550,16650,
    16750,16850,16950,17050,17150,17250,17350,17450,17550,17650,17750,17850,17950,18050,
    18150,18250,18350,18500,18650,18900,19400,19800,20200,20550,20900,21200,21550,22000,
    22200,22400,22600,22800,23050,23200,23300,23400,23550,23800,23950,24100,24300,24450,
    24550,24650,24750,24850,25000,25150,25350,25650,26050,26600,27200,27700,28000,28150,
    28300,28450,28600,28750,28900,29050,29200,29350,29500,29700,30100,30700,31400};
constexpr int broken=int(std::size(meeting))-1, dormant=broken+1;
constexpr float wakeTime=meeting[broken]/1000.f;
constexpr int exposure[]{0,340,530,820,990,1150,1280,1440,1610,1850,2300,3200,3260,
    4100,4200,4300,4900,5420,5980,6760,7720,8700,9620,10540,11400,12300,13240};
using Lesson=PowerHouse::Lesson;
constexpr int stumble[]{0,240,480,720,960,1120,1280,1440,1600,1760,1920,2080,2240,2380,2520,2660,
    2800,2940,3080,3220,3360,3480,3600,3720,3840,3960,4080,4200,4320,4480,4640,4800};
constexpr float gripTime=Lesson::duration, walkTime=15.6f;
constexpr int firstStep=Lesson::frames,wreck=firstStep+std::size(stumble)-1;
template<size_t N> int frameAt(const int (&starts)[N],float seconds) {
    return int(std::upper_bound(starts,starts+N,int(seconds*1000+.5f))-starts)-1;
}
// Reuse the Pixelart MCP focus track between camera stops.
float focusTrack(float t) {
    return DefeatShot::sample(DefeatShot::focus,t*(std::size(DefeatShot::focus)-1));
}
SDL_FPoint project(PowerHouse::Tile p) {
    return {32.f*(p.u+p.v),16.f*(p.u-p.v)};
}
SDL_FPoint mix(SDL_FPoint a,SDL_FPoint b,float t) {
    return {std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t)};
}
constexpr Sound noise[]{Sound::Steam,Sound::Bolt,Sound::Memory};
// Back-wall bays for water, steam, induction, diesel and the reactor.
constexpr int sources[]{0,3,6,8,9};
constexpr PowerHouse::Tile grates[]{{9,9},{19,19},{29,29},{39,39}};
}

PowerEscape::Texture PowerEscape::load(const char* name) {
    return Texture(FigureAnimations::load(renderer,name));
}

PowerEscape::PowerEscape(SDL_Renderer* r,const GameSettings& options,bool staged)
    : renderer(r),settings(options),hero(r) {
    hero.faceWhileIdle(1);
    queue={
        {&wall,"assets/story_escape_wall.png"},
        {&floor,"assets/story_escape_floor.png"},
        {&lift,"assets/story_escape_lift.png"},
        {&vent,"assets/story_escape_vent.png"},
        {&brokenLines,"assets/story_broken_lines.png"},
        {&memorySheet,"assets/story_first_sight.png"},
        {&lifting,"assets/story_lifting.png"},
        {&hall,"assets/story_plant_hall.png"},
        {&bus,"assets/story_plant_bus.png"},
        {&feeder,"assets/story_plant_feeder.png"},
        {&joint,"assets/story_plant_joint.png"},
        {&crane,"assets/story_plant_crane.png"},
        {&rafters,"assets/story_plant_rafters.png"},
        {&light,"assets/story_wake_light.png"},
        {&structure,"assets/story_foundry_structure.png"},
        {&archive,"assets/story_foundry_archive.png"},
        {&rackPower,"assets/story_plant_rack_power.png"},
        {&conveyor,"assets/story_foundry_conveyor.png"},
        {&scraps,"assets/story_foundry_scraps.png"},
        {&prototypes,"assets/story_prototypes.png"},
        {&transmission,"assets/story_plant_transmission.png"},
        {&actuators,"assets/story_plant_actuators.png"},
        {&devices,"assets/story_unique_devices.png"},
        {&optics,"assets/story_optics.png"},
        {&specimens,"assets/story_unique_specimens.png"},
        {&backwall,"assets/story_backwall.png"},
        {&serviceUnits,"assets/story_service_units.png"},
        {&fixtures[0],"assets/story_foundry_gestures.png"},
        {&fixtures[1],"assets/story_foundry_sorter.png"},
        {&fixtures[2],"assets/story_foundry_wreck.png"},
        {&fixtures[3],"assets/story_foundry_vat.png"},
        {&generators[0],"assets/story_plant_water.png"},
        {&generators[1],"assets/story_plant_steam.png"},
        {&generators[2],"assets/story_plant_induction.png"},
        {&inductionStart,"assets/story_plant_induction_start.png"},
        {&generators[3],"assets/story_plant_diesel.png"},
        {&generators[4],"assets/story_plant_atomic.png"},
        {&machines[0],"assets/story_awakening.png"},
        {&encounter,"assets/story_grasp.png"},
        {&machines[1],"assets/story_motor_learning.png"},
        {&machines[2],"assets/story_escape_dynamo.png"},
        {&machines[3],"assets/story_escape_tape.png"},
        {&machines[4],"assets/story_tunnel.png"},
        {&flight,"assets/story_flight.png"},
        {&road,"assets/story_road.png"},
        {&crossing,"assets/story_crossing.png"},
        {&traveller,"assets/story_traveller.png"}
    };
    if (!staged) {
        for (auto [target,file]:queue) *target=load(file);
        queue.clear();
        prepare();
    }
}

bool PowerEscape::prepare() {
    // At most one decoded sheet is held alongside the GPU textures.
    // Even the largest prologue atlases transfer in small row batches.
    if (!queue.empty() && (decoding.valid() || uploadSheet)) {
        auto [target,file]=queue.back();
        if (!uploadSheet) {
            if (decoding.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return false;
            uploadSheet=decoding.get();
            if (uploadSheet) target->reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,
                                          SDL_TEXTUREACCESS_STATIC,uploadSheet->w,uploadSheet->h));
            if (*target) {
                SDL_SetTextureBlendMode(target->get(),SDL_BLENDMODE_BLEND);
                SDL_SetTextureScaleMode(target->get(),SDL_SCALEMODE_NEAREST);
                uploadRow=0;
            } else SDL_Log("Could not prepare %s",file);
        }
        if (*target) {
            const int rows=std::min(uploadSheet->h-uploadRow,std::max(1,2*1024*1024/uploadSheet->pitch));
            const SDL_Rect area{0,uploadRow,uploadSheet->w,rows};
            const auto* start=static_cast<Uint8*>(uploadSheet->pixels)+uploadRow*uploadSheet->pitch;
            if (!SDL_UpdateTexture(target->get(),&area,start,uploadSheet->pitch)) {
                SDL_Log("Could not upload %s: %s",file,SDL_GetError());
                target->reset();
            }
            uploadRow+=rows;
            if (*target && uploadRow<uploadSheet->h) return false;
        }
        uploadSheet.reset();
        queue.pop_back();
    }
    if (!queue.empty()) {
        decoding=std::async(std::launch::async,[file=getAssetPath(queue.back().path)] {
            Surface image(IMG_Load(file.c_str()),SDL_DestroySurface);
            if (image && image->format!=SDL_PIXELFORMAT_RGBA32)
                image.reset(SDL_ConvertSurface(image.get(),SDL_PIXELFORMAT_RGBA32));
            return image;
        });
        return false;
    }
    if (phase==Lifting && !lifting) change(Wake);
    if (light) SDL_SetTextureBlendMode(light.get(),SDL_BLENDMODE_MOD);
    if (inductionStart) SDL_SetTextureBlendMode(inductionStart.get(),SDL_BLENDMODE_ADD);
    if (structure) SDL_SetTextureBlendMode(structure.get(),SDL_BLENDMODE_BLEND);
    return true;
}

void PowerEscape::change(Phase state) {
    if (phase==Lifting) lifting.reset();
    if (state==Explore) memorySheet.reset();
    if (state==Mercy && !trainingMemory()) memorySheet=load("assets/story_selection.png");
    if (state==Prime) drive={};
    phase=state;
    elapsed=0;
    if (state!=Outside) held={};
    path.clear();
}

bool PowerEscape::reading() const {
    return phase==Recall || (phase==FirstSight && std::lround(elapsed*1000)>=memories[memory].duration) ||
           (trainingMemory() && std::lround(elapsed*1000)>=trialFrames*trialMs) ||
           (phase==Reflect && (plant.opened==2 || (plant.opened==3 && elapsed>=4.5f)));
}

bool PowerEscape::driving(int bay) const {
    return bay==plant.opened+1 &&
        (phase==Prime || phase==LearnGrip || phase==GripHeld || phase==Engage);
}

bool PowerEscape::atSwitch() const {
    const auto goal=project(plant.goal());
    return std::abs(feet.x-goal.x)<=56 && std::abs(feet.y-goal.y)<=39;
}

void PowerEscape::approach(Point destination) {
    if (!plant.clear(destination)) return;
    if (plant.direct(feet,destination)) {
        path={destination};
        return;
    }
    // A legal position near a machine can sit in a cell whose centre is
    // blocked. Attach each endpoint to a nearby visible routing node.
    const auto node=[&](Point p) {
        const auto origin=PowerHouse::tile(p);
        if (plant.walkable(origin) && plant.direct(p,PowerHouse::project(origin))) return origin;
        for (auto d:PowerHouse::directions) {
            const auto candidate=origin+d;
            if (plant.walkable(candidate) && plant.direct(p,PowerHouse::project(candidate))) return candidate;
        }
        return origin;
    };
    const auto start=node(feet),end=node(destination);
    auto route=plant.route(start,end);
    if (route.empty() && start!=end) return;
    route.push_back(start);
    std::vector<Point> waypoints{destination};
    for (auto tile:route) {
        const auto p=PowerHouse::project(tile);
        if (!plant.direct(waypoints.back(),p)) return;
        waypoints.push_back(p);
    }
    if (!plant.direct(feet,waypoints.back())) return;
    path=std::move(waypoints);
}

void PowerEscape::move(float seconds) {
    const int dx=held[3]-held[1],dy=held[2]-held[0];
    if (dx || dy) {
        feet=plant.walk(feet,float(dx),float(dy),seconds);
        return;
    }
    float travel=seconds*PowerHouse::speed;
    while (travel>0 && !path.empty()) {
        // Skip redundant corners so click-to-walk also moves in straight lines.
        while (path.size()>1 && plant.direct(feet,path[path.size()-2])) path.pop_back();
        const auto target=path.back();
        const float distance=std::hypot(target.x-feet.x,target.y-feet.y);
        if (distance>travel) {
            feet.x=std::lerp(feet.x,target.x,travel/distance);
            feet.y=std::lerp(feet.y,target.y,travel/distance);
            break;
        }
        feet=target;
        travel-=distance;
        path.pop_back();
    }
}

void PowerEscape::interact() {
    if (phase==Lifting) change(Wake);
    else if (phase==Wake) change(Explore);
    else if (phase==Recall) change(FirstSight);
    else if (phase==FirstSight && reading()) {
        if (memory==lastMemory) change(Explore);
        else { ++memory; change(FirstSight); }
    } else if (phase==Reflect && reading()) {
        change(Explore);
    } else if (phase==GripHeld) change(Engage);
    else if (phase==Explore && plant.opened && atSwitch()) {
        second=false;
        if (plant.goal()==PowerHouse::exit) change(Outside);
        else if (plant.opened==1) change(Decide);
        else change(Prime);
    } else if (phase==Decide) {
        rewardDoubt=second;
        change(Prime);
    } else if (phase==Witness) {
        silenced=second;
        ++plant.opened;
        change(Reflect);
    }
}

void PowerEscape::handleEvent(const SDL_Event& e) {
    int w,h;
    Display::size(renderer,&w,&h);
    pointer.update(e,w,h);
    if (e.type==SDL_EVENT_WINDOW_FOCUS_LOST) {
        held={};
        path.clear();
        valley.target.reset();
        steering=0;
    }
    if (e.type==SDL_EVENT_KEY_DOWN || e.type==SDL_EVENT_KEY_UP) {
        if (e.key.repeat) return;
        const auto code=e.key.scancode;
        if (choosing() && e.type==SDL_EVENT_KEY_DOWN) {
            if (code==SDL_SCANCODE_LEFT || code==SDL_SCANCODE_1 || code==settings.camera[1]) second=false;
            if (code==SDL_SCANCODE_RIGHT || code==SDL_SCANCODE_2 || code==settings.camera[3]) second=true;
        }
        constexpr SDL_Scancode arrows[]{SDL_SCANCODE_UP,SDL_SCANCODE_LEFT,SDL_SCANCODE_DOWN,SDL_SCANCODE_RIGHT};
        for (int i=0;i<4;++i) {
            if (code!=settings.camera[i] && code!=arrows[i]) continue;
            held[i]=e.type==SDL_EVENT_KEY_DOWN && (phase==Explore || phase==Outside);
            if (held[i]) path.clear();
            return;
        }
        if (e.type==SDL_EVENT_KEY_DOWN &&
            (code==SDL_SCANCODE_E || code==SDL_SCANCODE_SPACE || code==SDL_SCANCODE_RETURN)) interact();
        return;
    }
    if (!((e.type==SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button==SDL_BUTTON_LEFT &&
           e.button.which!=SDL_TOUCH_MOUSEID && !pointer.finger) ||
          (e.type==SDL_EVENT_FINGER_DOWN && pointer.finger==e.tfinger.fingerID))) return;
    const auto camera=view(w,h);
    if (phase==Outside) {
        steering=0;
        valley.aim((pointer.point.x-camera.x)/camera.zoom,(pointer.point.y-camera.y)/camera.zoom);
        return;
    }
    if (SDL_PointInRectFloat(&pointer.point,&camera.skip)) {
        change(Done);
        return;
    }
    if (opening() && !(phase==FirstSight && memory==lastMemory && reading()) &&
        SDL_PointInRectFloat(&pointer.point,&camera.walk)) {
        change(Explore);
        return;
    }
    if ((phase==FirstSight || trainingMemory()) && reading() && SDL_PointInRectFloat(&pointer.point,&camera.again)) {
        change(phase);
        return;
    }
    if ((phase==Lifting || (reading() && !trainingMemory()) || phase==GripHeld) &&
        SDL_PointInRectFloat(&pointer.point,&camera.action)) {
        interact();
        return;
    }
    if (choosing()) {
        for (bool option:{false,true}) {
            const auto box=camera.answer(option);
            if (SDL_PointInRectFloat(&pointer.point,&box)) {
                second=option;
                interact();
                return;
            }
        }
    }
    if (phase!=Explore) return;
    const float x=(pointer.point.x-camera.x)/camera.zoom, y=(pointer.point.y-camera.y)/camera.zoom;
    const auto target=project(plant.goal());
    if (plant.opened && atSwitch() && SDL_PointInRectFloat(&pointer.point,&camera.action)) {
        interact();
        return;
    }
    if (std::abs(x-target.x)<(plant.opened==0 ? 88 : 52) &&
        y>=target.y-(plant.opened==0 ? 156 : 136) && y<=target.y+12) {
        if (atSwitch()) interact();
        else approach(PowerHouse::project(plant.goal()));
        return;
    }
    approach({x,y});
}

SDL_FPoint PowerEscape::position() const {
    return {feet.x,feet.y};
}

bool PowerEscape::update(double dt,SoundMask& sounds) {
    const float step=std::clamp(float(dt),0.f,.1f);
    const auto before=position();
    if (elapsed==0 && step>0 && (phase==LearnGrip || (phase==Engage && plant.opened)))
        sounds|=cue(noise[plant.opened]);
    const auto crossed=[&](int at) {
        return std::lround(elapsed*1000)<at && std::lround((elapsed+step)*1000)>=at;
    };
    if (phase==Lifting) {
        if (crossed(1200)) sounds|=cue(Sound::Scan);
        for (int i=0;i<int(std::size(benches));++i) {
            const int start=liftStart(i);
            if (crossed(start+6*bayFrameMs)) sounds|=cue(benches[i].attempt);
            if (!benches[i].passed && crossed(start+12*bayFrameMs)) sounds|=cue(Sound::NutRoll);
            if (crossed(start+15*bayFrameMs)) sounds|=cue(benches[i].passed ? Sound::Fixed : Sound::Reject);
            if (!benches[i].passed && crossed(start+19*bayFrameMs)) sounds|=cue(Sound::Seal);
        }
        elapsed+=step;
        clock=std::fmod(clock+step,2.f);
        if (std::lround(elapsed*1000)>=tankMs) change(Wake);
        return false;
    }
    // Both sides of the glass use the same three beats, even at low frame rates.
    if ((phase==FirstSight && memory==lastMemory) || (phase==Reflect && plant.opened==3)) {
        if (crossed(memories[lastMemory].cueMs) || crossed(480) || crossed(1400)) sounds|=cue(Sound::Hammer);
    }
    if (phase==FirstSight) {
        if (reading()) return false;
        const auto& shot=memories[memory];
        if (memory!=lastMemory && (shot.cueMs ? crossed(shot.cueMs) : elapsed==0 && step>0)) sounds|=cue(shot.sound);
        elapsed=std::min(elapsed+step,shot.duration/1000.f);
        return false;
    }
    if (trainingMemory()) {
        if (phase==Mercy) {
            if (crossed(15*trialMs)) sounds|=cue(Sound::Reject);
        } else {
            if (crossed(10*trialMs)) sounds|=cue(Sound::Slash);
            if (crossed(11*trialMs)) sounds|=cue(Sound::Hit);
            if (crossed(15*trialMs)) sounds|=cue(Sound::Fixed);
        }
        elapsed+=step;
        if (std::lround(elapsed*1000)>=trialFrames*trialMs+trainingLines[phase-Mercy].holdMs)
            change(phase==Mercy ? Reflex : Explore);
        return false;
    }
    if (phase==Outside) {
        if (pointer.down) {
            steering+=step;
            if (steering>=.25f) {
                int w,h;
                Display::size(renderer,&w,&h);
                const auto camera=view(w,h);
                valley.aim((pointer.point.x-camera.x)/camera.zoom,(pointer.point.y-camera.y)/camera.zoom);
            }
        } else {
            if (steering>=.25f) valley.target.reset();
            steering=0;
        }
        valley.update(step,held[3]-held[1],held[2]-held[0],sounds);
        return valley.arrived;
    }
    if (phase==Explore && plant.opened==3) {
        if (crossed(120)) sounds|=cue(Sound::Hammer);
        if (crossed(700)) sounds|=cue(Sound::Discharge);
        if (crossed(1550)) sounds|=cue(Sound::DarkBeam);
        if (crossed(1850)) sounds|=cue(Sound::GlassBreak);
    }
    if (driving(plant.opened+1)) {
        const auto liftBefore=drive.lift(plant.opened);
        const auto previous=drive.turns();
        drive.advance(step,phase==Engage);
        if (phase==Prime) {
            // Use the same tolerance as the pulse animation at exact frame boundaries.
            const auto passes=[&](double turn) { return previous+1e-6<turn && drive.turns()+1e-6>=turn; };
            if (passes(.25)) sounds|=cue(Sound::Hammer);
            if (plant.opened==2 && (passes(.5) || passes(1.5))) sounds|=cue(Sound::Engine);
            if (passes(1)) sounds|=cue(plant.opened ? Sound::Bolt : Sound::Steam);
        }
        if (liftBefore<0 && drive.lift(plant.opened)>=0) sounds|=cue(Sound::Lift);
    }
    if (phase==Wake) {
        if (crossed(poses[5]) || crossed(poses[6])) sounds|=cue(Sound::GlassCrack);
        if (crossed(poses[7])) sounds|=cue(Sound::Lift);
        if (crossed(poses[8])) sounds|=cue(Sound::GlassBreak)|cue(Sound::Steam);
        if (crossed(poses[15])) sounds|=cue(Sound::Splash);
        if (crossed(poses[17])) sounds|=cue(Sound::Land);
        if (crossed(poses[28])) sounds|=cue(Sound::Bolt);
        // The slow first approach, the crossing and the retreat use different strides.
        for (int footfall:{5,9,13,17,32,36,40,44,48,52,56,60,88,98,102,106})
            if (crossed(meeting[footfall])) sounds|=cue(Sound::Step);
        if (crossed(meeting[69])) sounds|=cue(Sound::Scan);
        if (crossed(meeting[72])) sounds|=cue(Sound::Servo);
        if (crossed(meeting[75])) sounds|=cue(Sound::Grasp);
        if (crossed(meeting[81])) sounds|=cue(Sound::Buckle);
        if (crossed(meeting[83])) sounds|=cue(Sound::Discharge);
        if (crossed(meeting[88])) sounds|=cue(Sound::Collapse);
    } else if (phase==LearnGrip) {
        // Step back from the glass so the observer cannot obscure the copy.
        if (feet.y<0) feet=plant.walk(feet,0,1,std::min(step,-feet.y/PowerHouse::speed));
        const auto pose=[&](int i) { return crossed(i*Lesson::frameMs); };
        if (pose(3) || pose(42) || pose(82)) sounds|=cue(Sound::Scan);
        if (pose(10) || pose(49) || pose(89)) sounds|=cue(Sound::Servo);
        if (pose(26) || pose(71)) sounds|=cue(Sound::Reject);
        if (pose(62) || pose(102)) sounds|=cue(Sound::Grasp);
        if (pose(69)) sounds|=cue(Sound::NutRoll);
        if (pose(86)) sounds|=cue(Sound::Seal);
        if (pose(115)) sounds|=cue(Sound::Fixed);
    } else if (phase==Engage && !plant.opened) {
        if (crossed(stumble[4]) || crossed(stumble[10])) sounds|=cue(Sound::Step);
        if (crossed(stumble[12])) sounds|=cue(Sound::Buckle);
        if (crossed(stumble[18])) sounds|=cue(Sound::StoneHit)|cue(Sound::NutRoll);
        if (crossed(stumble[20])) sounds|=cue(Sound::Collapse);
        if (crossed(Lesson::weighMs+370)) sounds|=cue(Sound::Servo);
        if (crossed(Lesson::weighMs+870)) sounds|=cue(Sound::Fixed);
        if (crossed(Lesson::tubeMs+120)) sounds|=cue(Sound::Steam);
        if (crossed(Lesson::fanMs)) sounds|=cue(Sound::Engine);
        if (crossed(Lesson::fanMs+500)) sounds|=cue(Sound::Buckle);
    } else if (phase==Engage && plant.opened==1 && crossed(600)) {
        sounds|=cue(Sound::Discharge);
    } else if (phase==Engage && plant.opened==2 && !elapsed && step>0) {
        sounds|=cue(Sound::TapeStart);
    }
    elapsed+=step;
    clock=std::fmod(clock+step,6.f);
    if (phase==Wake && std::lround(elapsed*1000)>=(encounter ? meeting[broken] : meeting[0]))
        change(memorySheet ? Recall : Explore);
    if (phase==Prime && drive.ready()) change(plant.opened ? Engage : LearnGrip);
    if (phase==LearnGrip && elapsed+.0001f>=gripTime) change(GripHeld);
    if (phase==GripHeld && elapsed+.0001f>=3.f) change(Engage);
    if (phase==Reflect && plant.opened==1 && elapsed+.0001f>=3.f) change(Mercy);
    if (phase==Engage) {
        if (drive.lift(plant.opened)>=1.36f && elapsed+.0001f>=(plant.opened==0 ? walkTime : machineTime)) {
            if (plant.opened==2) change(Witness);
            else {
                ++plant.opened;
                change(Reflect);
            }
        }
    }
    if (phase==Reflect && plant.opened==3 && elapsed>=6) change(Explore);
    if (phase==Explore) {
        move(step);
        if (plant.goal()==PowerHouse::exit && atSwitch() && feet.x>=project(PowerHouse::exit).x-8)
            change(Outside);
    }
    if (!plant.opened && (phase==Wake || phase==Explore) &&
        lesson.observe(step,phase==Explore && atSwitch())) change(Prime);
    auto after=position();
    // Pressure catches up from behind. No damage or countdown while the
    // player is learning the controls, and a clear route back remains.
    for (int i=0;i<=plant.opened;++i) {
        auto& age=pressure[i];
        if (age==0 && after.x<project(grates[i]).x+48) continue;
        if (age==0) sounds|=cue(Sound::Steam);
        age=std::min(2.f,age+step);
    }
    const float dx=after.x-before.x,dy=after.y-before.y;
    const float distance=std::hypot(dx,dy);
    if (phase==Explore && distance>0) {
        if (stepDistance<=0) {
            sounds|=cue(Sound::Step);
            stepDistance+=35;
        }
        stepDistance-=distance;
    } else stepDistance=0;
    // The chamber clip owns the hero until the handoff. Starting a hidden
    // idle gesture here would replace the last pose midway through a gesture.
    if (!opening()) hero.update(dt,dx,dy,distance);
    return phase==Done;
}

SDL_FPoint PowerEscape::View::screen(SDL_FPoint p) const {
    return {x+zoom*p.x,y+zoom*p.y};
}

SDL_FRect PowerEscape::View::answer(bool second) const {
    const float ui=skip.h/34;
    auto box=action;
    if (w<510*ui) box.y-=second ? 0 : 50*ui;
    else {
        box.w=std::min((w-30*ui)/2,246*ui);
        box.x=w*.5f+(second ? 5*ui : -box.w-5*ui);
    }
    return box;
}

PowerEscape::View PowerEscape::view(int w,int h) const {
    const auto foot=position();
    auto focus=SDL_FPoint{foot.x+std::clamp((project(plant.goal()).x-foot.x)*.38f,-60.f,60.f),foot.y-92};
    const float scale=std::max(.25f,std::min(w/(w<h ? 356.f : 540.f),h/455.f));
    float zoom=scale;
    const bool training=phase==LearnGrip || phase==GripHeld || (phase==Engage && !plant.opened);
    // On narrow screens the result display must fit next to the copy.
    const bool pod=training || (phase==Prime && plant.opened==0);
    const float fit=std::max(1.f,std::min(w/(pod ? 1.6f : 1.35f),float(h)));
    struct Shot { float time; SDL_FPoint focus; float field; };
    const auto follow=[&](const auto& shots,float time) {
        for (std::size_t i=1;i<std::size(shots);++i) {
            const auto& from=shots[i-1];
            const auto& to=shots[i];
            if (time>to.time) continue;
            const float t=focusTrack((time-from.time)/(to.time-from.time));
            focus=mix(from.focus,to.focus,t);
            zoom=fit/std::lerp(from.field,to.field,t);
            break;
        }
    };
    if (phase==Wake) {
        // Pause on each face, then keep both wrists in shot through the release.
        const Shot shots[]{
            {0,{192,-111},74}, {1.6f,{192,-106},103},
            {2.85f,{192,-94},169}, {3.45f,{192,-75},201},
            {4.15f,{192,-26},134},
            {5.4f,{192,-19},107}, {6.45f,{192,-23},119},
            {7.6f,{175,-14},125}, {8.7f,{153,-9},140},
            {11.6f,{119,7},114}, {13.4f,{116,7},104},
            {15.2f,{150,1},154}, {17.f,{195,2},144},
            {19.f,{260,4},119}, {20.3f,{258,3},93},
            {21.55f,{255,1},69}, {22.25f,{255,1},69},
            {23.f,{263,4},90}, {24.7f,{263,4},90},
            {25.8f,{258,7},110}, {27.8f,{257,7},111},
            {29.65f,{219,-14},169}, {wakeTime,focus,fit/scale}
        };
        follow(shots,elapsed);
    } else if (phase==Prime && plant.opened==0) {
        // Follow the first turn from the dynamo, through the relay, down the rack to the pod.
        const auto station=project(plant.goal());
        const Shot shots[]{
            {0,focus,fit/scale}, {.8f,{843,-295},250}, {1.35f,{742,-306},210},
            {1.92f,{676,-258},221}, {2.35f,{702,-198},248},
            {2.7f,{station.x,-152},218}, {float(PowerHouse::Drive::connected),{station.x,-106},204}
        };
        follow(shots,elapsed);
    } else if (phase==Prime) {
        const auto station=project(plant.goal());
        const float generator=sources[plant.opened+1]*256.f+128;
        const Shot shots[]{
            {0,focus,fit/scale}, {.8f,{generator,-285},290},
            {1.8f,{generator,-280},266}, {2.3f,{generator,-208},234},
            {2.7f,{station.x,-152},218}, {float(PowerHouse::Drive::connected),{station.x,-106},204}
        };
        follow(shots,elapsed);
    } else if (training) {
        // Follow the signal from the example to the copy, then the falling nut.
        const auto station=project(plant.goal());
        const auto local=[&](float x,float y) { return SDL_FPoint{station.x-96+x,station.y-166+y}; };
        const Shot shots[]{
            {0,{station.x,-106},204}, {1.2f,local(67,74),108},
            {2.7f,local(93,86),76}, {4.7f,local(96,86),75}, {6.1f,local(116,81),99},
            {8.4f,local(96,86),78}, {10.2f,local(98,86),72}, {11.6f,local(98,86),72},
            {12.6f,local(115,82),97}, {15.2f,local(95,86),76}, {16.8f,local(97,86),72},
            {18.4f,local(96,81),75}, {gripTime,local(114,86),78},
            {gripTime+1.9f,local(114,86),78}, {gripTime+3.3f,local(129,89),72},
            {gripTime+4.8f,local(125,86),84},
            // Follow the discarded step from the right pan into the extraction fan.
            {gripTime+6.5f,{690,101},182}, {gripTime+8.1f,{693,100},163},
            {gripTime+8.8f,{754,87},142}, {gripTime+10.9f,{883,87},137},
            {gripTime+11.7f,{935,97},164}, {gripTime+12.9f,{944,102},166},
            {gripTime+14.2f,{station.x+256,-8},fit/(scale*.8f)},
            {gripTime+walkTime,focus,fit/scale}
        };
        follow(shots,phase==LearnGrip ? elapsed : phase==GripHeld ? gripTime : gripTime+elapsed);
    } else if (phase==Engage) {
        const auto panel=project(plant.goal());
        const SDL_FPoint source=plant.opened==2 ? SDL_FPoint{2142,28} : SDL_FPoint{panel.x,panel.y-70};
        const Shot shots[]{
            {0,{panel.x,-106},204}, {1.2f,{panel.x,-80},220},
            {3.f,source,fit/(scale*1.35f)}, {6.f,source,fit/(scale*1.35f)},
            {8.4f,{panel.x+256,-8},fit/(scale*.78f)},
            {9.6f,{panel.x+256,-8},fit/(scale*.78f)}, {machineTime,focus,fit/scale}
        };
        follow(shots,elapsed);
    } else if (phase==Outside) {
        // Follow the terrain, keeping the landing in view during the leap.
        zoom=std::min(w/132.f,h/122.f);
        const float span=w/zoom;
        focus.x=span>=ValleyPath::end ? ValleyPath::end*.5f :
            std::clamp(valley.x+span*.09f,span*.5f,ValleyPath::end-span*.5f);
        focus.y=65+67*valley.descent()+17*std::clamp((valley.x-705)/100,0.f,1.f);
    }
    const float ui=std::max(w<h ? 1.f : .75f,std::min(w/720.f,h/480.f));
    const float width=std::min(w-16.f,302*ui);
    View camera{renderer,w,h,zoom,w*.5f-zoom*focus.x,h*.5f-zoom*focus.y,
            {(w-width)/2,h-55*ui,width,44*ui},{w-142*ui,8*ui,134*ui,34*ui}};
    if (opening() || trainingMemory()) {
        const float side=std::min(camera.skip.w,(w-32*ui)/3);
        camera.walk={w-8*ui-side,h-42*ui,side,34*ui};
        camera.again={8*ui,camera.walk.y,side,34*ui};
        camera.action={(w-side)/2,camera.walk.y,side,34*ui};
        if (trainingMemory()) camera.skip=camera.walk; // Keep both scores visible.
    }
    return camera;
}

// Paint back to front. Project both ends of a tile to the same rounded
// screen grid, so adjoining metal plates stay together during camera moves.
void PowerEscape::View::stamp(const Texture& sheet,int frame,float left,float top,float sw,float sh,int columns) const {
    const auto a=screen({left,top}),b=screen({left+sw,top+sh});
    if (!sheet || a.x>=w || a.y>=h || b.x<0 || b.y<0) return;
    const SDL_FRect src{(columns ? frame%columns : frame)*sw,columns ? (frame/columns)*sh : 0,sw,sh};
    const SDL_FRect dst{std::floor(a.x),std::floor(a.y),
                        std::ceil(b.x)-std::floor(a.x),std::ceil(b.y)-std::floor(a.y)};
    SDL_RenderTexture(renderer,sheet.get(),&src,&dst);
}

void PowerEscape::drawValley(const View& camera) {
    // The hero, water and falling factory have independent clocks.
    // The terrain atlas starts with five animated strips (16/16/24/16/24),
    // followed by the static scenery in morgenhain-flucht-ins-tal.
    const auto& p=valley;
    const auto stamp=[&](const Texture& sheet,int frame,float x,float y) {
        camera.stamp(sheet,frame,x,y,192,112,10);
    };
    const int tick=int(p.age*10);
    const float top=-camera.y/camera.zoom;
    const float left=-camera.x/camera.zoom;
    const float bottom=top+camera.h/camera.zoom;
    const float right=left+camera.w/camera.zoom;
    const float horizon=std::round(67*p.descent()+27*std::clamp((p.x-450)/300,0.f,1.f));
    // Distant ridges move much more slowly than the trees.
    const float sky=std::floor(left*.95f+(right-left-214)*.55f);
    for (float x=sky+192*std::floor((left-sky)/192);x<right;x+=192) {
        for (float y=horizon-112;y>top-112;y-=112) stamp(road,98,x,y);
        // Only one stretch of the horizon contains the moon and the village.
        stamp(road,x==sky ? tick%16 : 105,x,horizon);
        for (float y=horizon+112;y<bottom;y+=112) stamp(road,97,x,y);
    }
    const auto rock=[&](float x,float start) {
        for (float y=start;y<bottom;y+=112) stamp(road,96,x,y);
    };
    rock(0,112);
    rock(169,172);
    rock(324,183);
    rock(516,183);
    rock(1000,196);
    stamp(road,99,0,103);
    stamp(flight,std::min(99,int(p.age/.07f)),0,0);
    stamp(road,101,228,71);
    stamp(road,16+tick%16,169,60);
    stamp(road,103,122,60);
    stamp(road,106,108,124);
    stamp(road,32+tick%24,324,71);
    stamp(road,32+(tick+11)%24,516,71);
    stamp(road,100,324,-28);
    stamp(road,100,516,-28);
    stamp(road,101,605,71);
    stamp(road,56+tick%16,687,89);
    stamp(road,102,616,111);
    stamp(road,72+tick%24,773,94);
    stamp(road,72+(tick+7)%24,921,94);
    const int house=p.greeting>0 ? 48+std::min(11,int(p.greeting*12)) : tick%48;
    stamp(crossing,house,1000,84);
    stamp(road,104,923,122);

    if (!traveller) return;
    const auto sprite=[&](int frame,float x,float y,bool flip) {
        const SDL_FRect src{float(frame%10*44),float(frame/10*42),44,42};
        const auto foot=camera.screen({x,y});
        const float k=camera.zoom;
        const SDL_FRect dst{std::round(foot.x-(flip?24:20)*k),std::round(foot.y-37*k),44*k,42*k};
        SDL_RenderTextureRotated(renderer,traveller.get(),&src,&dst,0,nullptr,flip?SDL_FLIP_HORIZONTAL:SDL_FLIP_NONE);
    };
    int frame=26+int(p.age/.14f)%12;
    if (p.jumping()) frame=60+std::min(9,int(10*p.air/ValleyPath::flightTime));
    else if (p.swimming()) frame=16+(p.moving ? int(p.stride/2) : int(p.age*4))%10;
    else if (p.moving) frame=(p.descending()?8:0)+int(p.stride*8/26)%8;
    sprite(frame,p.x,p.height(),p.left);
    if (p.spray>0) sprite(70+std::clamp(int(10-p.spray/.07f),0,9),p.x,199,false);
}

void PowerEscape::drawWall(const View& camera) {
    if (wall) {
        const float side=std::ceil(192*camera.zoom*.8f);
        const SDL_FRect src{settings.quality==GameSettings::Economy ? 0.f : 192.f*(int(clock*8)%8),0,192,192};
        const float x0=std::floor(std::fmod(camera.x*.55f,side)),y0=std::floor(std::fmod(camera.y*.55f,side));
        for (float y=y0-side;y<camera.h;y+=side) for (float x=x0-side;x<camera.w;x+=side) {
            const SDL_FRect dst{x,y,side,side};
            SDL_RenderTexture(renderer,wall.get(),&src,&dst);
        }
    }
}

void PowerEscape::drawLifting(View camera) {
    const int ms=int(std::lround(elapsed*1000)), active=currentBay(ms);
    constexpr float width=88, height=112;
    const auto center=[](int i) -> SDL_FPoint {
        if (i<0) return {2*width,height};
        return {((i<4 ? i : 7-i)+.5f)*width,(i<4 ? .5f : 1.5f)*height};
    };
    const float ui=camera.skip.h/34;
    const float room=std::max(1.f,camera.walk.y-105*ui);
    const float wide=std::min(camera.w/(4*width),room/(2*height));
    const float close=std::min(camera.w/(width+20),room/height);
    const int from=active<0 ? (ms>=resultMs ? 7 : -1) : active-1;
    const int start=active<0 ? resultMs : liftStart(active)-approachMs;
    const float pan=focusTrack(std::clamp((ms-start)/float(approachMs),0.f,1.f));
    const auto focus=mix(center(from),center(active),pan);
    camera.zoom=std::lerp(from<0 ? wide : close,active<0 ? wide : close,pan);
    camera.x=camera.w*.5f-focus.x*camera.zoom;
    camera.y=50*ui+room*.5f-focus.y*camera.zoom;
    drawWall(camera);
    for (int i=0;i<int(std::size(benches));++i) {
        const int frame=std::clamp((ms-liftStart(i))/bayFrameMs,0,bayFrames-1);
        const auto p=center(i);
        const auto lightAt=[i](int bay) { return bay<0 || bay==i ? 255.f : 88.f; };
        const Uint8 value=Uint8(std::lerp(lightAt(from),lightAt(active),pan));
        SDL_SetTextureColorMod(lifting.get(),value,value,value);
        camera.stamp(lifting,i*bayFrames+frame,p.x-width/2,p.y-height/2,width,height,12);
    }
    SDL_SetTextureColorMod(lifting.get(),255,255,255);
}

void PowerEscape::drawHall(const View& camera) {
    const int frame=int(clock*8)%8;
    const int rack=PowerHouse::rackFrame(clock);
    const int turbine=PowerHouse::turbineFrame(clock);
    const int power=driving(1) ? drive.powerFrame() : turbine;
    constexpr float top=-405, rail=top+224;
    const int ambient=settings.quality==GameSettings::Economy ? 0 : frame;
    // The flywheel and its downstream equipment share a mechanical phase.
    // Power transfer remains visible at low graphics quality.
    for (int i=-2;i<14;++i) {
        const float x=i*256.f;
        if (camera.screen({x+256,0}).x<0 || camera.screen({x,0}).x>=camera.w) continue;
        // Even at idle, a generator feeds the relay and distribution rail
        // of its own section. The branch to the workstation has a valve.
        const int bay=std::max(0,int(std::upper_bound(std::begin(sources),std::end(sources),i)-std::begin(sources))-1);
        const int idle=settings.quality==GameSettings::Economy ? 0 : int(clock*4)%8;
        const int standby=bay>0 && bay<4 ? idle : ambient;
        const int output=bay==1 ? power/4 : driving(bay) ? drive.frame() : standby;
        if (i==sources[bay]) {
            camera.stamp(hall,ambient,x,top,256,224);
            int machine=(bay==0 || bay==4) ? turbine : output;
            // Keep the diesel crank in phase with the feed as the valve opens.
            if (bay==3) machine=driving(bay) ? drive.powerFrame() : turbine;
            camera.stamp(generators[bay],machine,x,top,256,224,8);
            if (bay==2 && driving(bay)) {
                const int spark=drive.ignitionFrame();
                if (spark>=0) camera.stamp(inductionStart,spark,x,top,256,192,8);
            }
        } else if (i==2) {
            camera.stamp(archive,rack,x,top,256,224);
        } else {
            constexpr int sections[]{1,4,5,7,10,11};
            const auto part=std::find(std::begin(sections),std::end(sections),i);
            if (part==std::end(sections)) camera.stamp(hall,ambient,x,top,256,224);
            else camera.stamp(backwall,8*int(part-std::begin(sections))+(i==1 ? rack : ambient),x,top,256,224,8);
        }
        camera.stamp(joint,output,x-16,top+170,32,48);
        for (int j=0;j<4;++j) camera.stamp(bus,output,x+64*j,rail,64,40);
    }
    // One sheet spans both wall panels. Its pickup (162,44) sits on the steam shaft (34,110).
    camera.stamp(rackPower,power,sources[1]*256.f-128,top+66,192,144,8);
    for (auto room:{PowerHouse::start,PowerHouse::exit})
        camera.stamp(joint,frame,project(room).x-16,rail+2,32,48);

    // Nearer hoists pass faster than the turbine floor.
    auto nearView=camera;
    nearView.zoom*=1.24f;
    nearView.x+=(camera.x-camera.w*.5f)*.24f;
    nearView.y+=(camera.y-camera.h*.5f)*.24f;
    for (int i=0;i<=12;++i) {
        if (i==6) nearView.stamp(crane,ambient,i*256.f-48,top-66,96,144);
        nearView.stamp(rafters,ambient,i*256.f-128,top-108,256,96);
    }
}

void PowerEscape::drawDeck(const View& camera) {
    // Steel floor continues under the rear wall, past the side pillars and
    // below the foreground safety rail. Pipe trenches have a visible bottom.
    for (int i=0;i<3;++i)
        for (int row=-2;row<=3;++row)
            camera.stamp(structure,1,1088.f+640*i,80.f*row,128,80);
    for (int row=PowerHouse::firstRow-1;row<=PowerHouse::lastRow+1;++row) {
        for (int col=-12+(row&1);col<=106;col+=2) {
            Tile p{(col+row)/2,(col-row)/2};
            const auto [x,y]=project(p);
            if (camera.screen({x+32,y+32}).x<0 || camera.screen({x-32,y-16}).x>=camera.w) continue;
            const int bridge=PowerHouse::span(p);
            if (bridge && !PowerHouse::deck(p)) continue;
            if (bridge>plant.opened && phase!=Witness) {
                if (phase==Engage && bridge==plant.opened+1) {
                    const float t=drive.lift(plant.opened)-.18f*(PowerHouse::distance(plant.goal(),p)-9);
                    if (t>=0) camera.stamp(lift,std::min(7,int(t*8)),x-32,y-16,64,72);
                }
                continue;
            }
            int face=bridge ? 3 : (p.u+3*p.v)%11==0 ? 1 : 0;
            if (std::find(std::begin(grates),std::end(grates),p)!=std::end(grates)) face=1;
            for (int i=1;i<=4;++i) {
                if (p!=PowerHouse::rooms[i]) continue;
                if (i<=plant.opened || (i==plant.opened+1 && (phase==Engage || phase==Witness))) face=5;
                else if (p==plant.goal()) face=4;
            }
            camera.stamp(floor,face,x-32,y-16,64,48);
        }
    }
    // Breaks are anchored to the fixed steel deck, clear of the three moving
    // bridge spans. Draw them before shadows, debris and the walking hero.
    struct Fault { int x,y,shape,offset; };
    constexpr Fault faults[]{
        {88,-40,1,4},{296,-40,0,1},{224,128,3,11},
        {448,48,2,7},{544,-32,1,12},{608,112,0,3},
        {736,16,1,5},{848,128,3,14},{992,16,0,8},
        {1312,16,1,2},{1440,160,2,7},{1568,16,0,10},{1648,96,1,0},
        {1936,48,0,13},{2080,144,3,1},{2256,48,1,9},{2336,-16,2,5},
        {2576,64,3,12},{2688,128,0,4},{2848,0,1,15},{2944,64,2,7}
    };
    for (const auto& fault:faults) {
        const int frame=settings.quality==GameSettings::Economy ? 0 : (int(clock*8)+fault.offset)%16;
        camera.stamp(brokenLines,fault.shape*16+frame,fault.x-64.f,fault.y-40.f,128,80,16);
    }
    for (int x=-384;x<3456;x+=128)
        camera.stamp(structure,0,float(x),-158,128,80);
    for (auto room:{PowerHouse::start,PowerHouse::exit})
        camera.stamp(feeder,int(clock*8)%8,project(room).x-16,-126,32,64);
    for (int y=-196;y<=230;y+=80) {
        camera.stamp(structure,4,-78,float(y),128,80);
        camera.stamp(structure,4,3022,float(y),128,80);
    }
    // Each feed is drawn from its generator outlet down to the local machine.
    // The belts wait for the first full delivery.
    for (int bay=1;bay<4;++bay) {
        const auto station=project(PowerHouse::rooms[bay]);
        const bool active=driving(bay);
        camera.stamp(transmission,drive.feedFrame(bay,active),station.x-24,-231,240,112,8);
        const int frame=active && drive.ready() ? drive.frame() : 0;
        camera.stamp(feeder,frame,station.x-16,-126,32,64);
        for (int j=-2;j<2;++j) {
            camera.stamp(conveyor,frame,station.x+96*j,-60,96,32);
        }
    }
    if (phase==Explore && plant.opened==3 && elapsed<2.5f)
        camera.stamp(flight,100+std::min(49,int(elapsed*20)),2120,-237,192,112,10);
    struct Remnant { int frame,x,y; };
    constexpr Remnant debris[]{
        {1,28,66},{2,170,112},{0,239,82},{0,398,10},{3,466,127},
        {0,584,-19},{0,650,40},{3,728,-91},{1,749,105},{0,923,49},{2,1035,68},
        {0,1241,40},{0,1380,5},{1,1394,76},{3,1443,151},{0,1588,66},{0,1676,20},
        {1,1905,-21},{2,1960,60},{1,2060,101},{1,2244,112},{2,2270,-11},
        {1,2544,7},{2,2620,31},{3,2650,122},{0,2827,56},{1,2944,83}
    };
    for (auto item:debris)
        camera.stamp(scraps,item.frame,item.x-32.f,item.y-32.f,64,48);
    for (int i=0;i<=plant.opened;++i) {
        if (pressure[i]<=0 || pressure[i]>=2) continue;
        const auto [x,y]=project(grates[i]);
        camera.stamp(vent,int(pressure[i]*8)%8,x-32,y-57,64,72);
    }
    const auto foot=position();
    // Contacts are sorted by the same ground anchors used for collision.
    // Shadows go down first, including under machines on the far aisle.
    const auto shadow=[&](float x,float y) {
        camera.stamp(structure,3,x-64,y-36,128,80);
    };
    if (structure) SDL_SetTextureAlphaMod(structure.get(),133);
    for (auto d:PowerHouse::fixtures)
        if (d.kind!=PowerHouse::Tube) shadow(float(d.x),float(d.y));
    for (auto room:PowerHouse::rooms) {
        const auto p=project(room);
        shadow(p.x,p.y-56);
    }
    if (structure) SDL_SetTextureAlphaMod(structure.get(),255);
    const int shot=phase==Wake ? frameAt(meeting,elapsed) : broken;
    bool drawn=phase==Wake;
    const auto drawHero=[&] {
        const auto anchor=camera.screen(foot);
        const float scale=camera.zoom*1.72f;
        hero.render(renderer,anchor.x-16*scale,anchor.y-29*scale,scale,0,0,1,true);
        drawn=true;
    };
    const auto before=[&](float x,float y,float width,float height=119) {
        if (!drawn && foot.y<y) drawHero();
        return phase!=Wake && drawn && y-foot.y<height && std::abs(x-foot.x)<width;
    };
    const auto stamp=[&](const Texture& sheet,int index,float x,float y,float w,float h,bool dim,int columns=0) {
        if (dim && sheet) SDL_SetTextureAlphaMod(sheet.get(),105);
        camera.stamp(sheet,index,x,y,w,h,columns);
        if (dim && sheet) SDL_SetTextureAlphaMod(sheet.get(),255);
    };
    const int walkMs=plant.opened ? Lesson::bridgeMs : phase==Engage ? int(std::lround(elapsed*1000)) : 0;
    const auto serviceFrame=[&](int bay) { return driving(bay) && drive.ready() ? drive.frame() : 8; };
    const int dynamoFrame=serviceFrame(2);
    const auto equipment=[&](bool front) {
        for (const auto& device:PowerHouse::fixtures) {
            if ((device.y>0)!=front) continue;
            const auto& sheet=device.kind<PowerHouse::Lens ? fixtures[device.kind] : device.optical() ? optics : devices;
            const auto columns=device.kind<PowerHouse::Condenser ? 8 : PowerHouse::deviceColumns;
            const float height=device.kind==PowerHouse::Batteries ? 98.f : 119.f;
            stamp(sheet,device.frame(clock,walkMs,dynamoFrame),device.x-80.f,device.y-119.f,160,144,
                  before(float(device.x),float(device.y),65,height),columns);
        }
    };
    equipment(false);
    // The local safety valves, spark gaps and work lamps sit on the belts.
    // Their first stroke coincides with the arriving pulse, including on mobile.
    for (int bay=1;bay<=3;++bay) {
        const float x=project(PowerHouse::rooms[bay]).x;
        const int frame=serviceFrame(bay);
        for (int offset:{-113,113}) {
            camera.stamp(offset<0 ? actuators : serviceUnits,9*(bay-1)+frame,x+offset-40,-109,80,96,9);
            if (bay==3 && frame<8 && actuators) {
                SDL_SetTextureBlendMode(actuators.get(),SDL_BLENDMODE_ADD);
                camera.stamp(actuators,27+frame,x+offset-40,-109,80,96,9);
                SDL_SetTextureBlendMode(actuators.get(),SDL_BLENDMODE_BLEND);
            }
        }
    }
    for (int i=0;i<5;++i) {
        auto [x,y]=project(PowerHouse::rooms[i]);
        y-=56;
        if (i==0)
            stamp(machines[0],shot<0 ? frameAt(poses,elapsed) : 39,x-80,y-129,
                  160,192,before(x,y,80),8);
        else if (i==1) {
            int frame=lesson.practiceFrame();
            if (plant.opened) frame=wreck;
            else if (phase==Prime) frame=lesson.finishPractice(elapsed/float(PowerHouse::Drive::connected));
            else if (phase==LearnGrip) frame=Lesson::frame(elapsed);
            else if (phase==GripHeld) frame=firstStep-1;
            else if (phase==Engage) frame=firstStep+frameAt(stumble,elapsed);
            stamp(machines[1],frame,x-96,y-110,192,144,before(x,y,90),8);
        } else {
            const int motion=driving(i) && drive.ready() ? drive.frame() : 0;
            const bool freeRunning=i==3 && !silenced && (phase==Witness || plant.opened==3);
            const int frame=i==4 ? PowerHouse::rackFrame(clock) : freeRunning ? int(clock*8)%8 : motion;
            stamp(machines[i],frame,x-64,y-101,
                  128,128,before(x,y,64));
        }
    }
    for (const auto& d:PowerHouse::prototypes) {
        const bool dim=before(float(d.x),float(d.y),44,d.kind==2 ? 31.f : 62.f);
        if (d.kind==1 && encounter) {
            // The final frame contains only the wreck, even after skipping or returning here.
            stamp(encounter,shot<0 ? dormant : shot,d.x-186.f,d.y-82.f,240,104,dim,8);
        } else {
            stamp(d.usesFirstSheet() ? prototypes : specimens,d.frame(clock),
                  d.x-48.f,d.y-70.f,96,88,dim,d.columns());
        }
    }
    equipment(true);
    if (!drawn) drawHero();
    for (int x=-384;x<3456;x+=128)
        camera.stamp(structure,2,float(x),188,128,80);
}

void PowerEscape::drawHud(const View& camera,int w,int h) {
    if (phase==Done) return;
    const float ui=camera.skip.h/34;
    const int size=std::max(2,int(std::round(2*ui)));
    const auto button=[&](SDL_FRect box,const std::string& value,bool active) {
        auto state=pointer.state(box,active);
        ButtonSkin::draw(renderer,box,state,ui);
        ButtonSkin::label(renderer,box,value,state,size);
    };
    const auto caption=[&](const std::string& text,SDL_Color color,float x,float y,float width) {
        Text label(size,color,1,renderer);
        label.fitLabel(text,width,20*ui,size);
        label.drawText(x<0 ? (w-label.measureTextWidth(text))*.5f : x,y,text,true,{18,19,42,235},7);
    };
    const auto message=[&](const std::string& line,float bottom,SDL_Color color=ButtonSkin::ivory) {
        const auto lines=Text(size,color,1,renderer,Text::Reading).wrap(line,w-32*ui);
        const float spacing=std::max(24*ui,11.f*size);
        float y=bottom-spacing*lines.size();
        if (phase==FirstSight || trainingMemory())
            y=std::min(y,(h+w*glimpseH/glimpseW)*.5f+14*ui);
        for (const auto& words:lines) {
            caption(words,color,-1,y,w-32*ui);
            y+=spacing;
        }
    };
    if (phase==Outside) {
        if (valley.x==ValleyPath::start && valley.age<6) {
            std::string help=i18n::tr("BEWEGEN");
            for (auto key:settings.camera) help+="  "+std::string(GameSettings::keyName(key));
            message(help,h-12*ui);
        }
        return;
    }
    constexpr const char* actions[]{"","ANTWORT WERTEN","BAND ABSPIELEN","INS FREIE RENNEN"};
    button(camera.skip,i18n::tr("UEBERSPRINGEN"),false);
    if (phase==Lifting) {
        const int ms=int(std::lround(elapsed*1000)), bay=currentBay(ms);
        caption(i18n::tr(bay<0 ? "DER FUNKE" : benches[bay].name),ButtonSkin::gold,16*ui,18*ui,camera.skip.x-28*ui);
        const char* line=ms<lineupMs ? "WIR WAREN ZU ACHT." : ms>=resultMs ? "DREI PLAETZE LEER. WIR WAREN NOCH FUENF." :
                         "HEBT DIE MUTTER BIS ZUR LINIE.";
        if (bay>=0 && ms>=liftStart(bay)+15*bayFrameMs)
            line=benches[bay].passed ? "BESTANDEN" : "AUSSORTIERT";
        message(i18n::tr(line),camera.walk.y-8*ui);
        button(camera.action,i18n::tr("ZUM TANK"),true);
        button(camera.walk,i18n::tr("LOSLAUFEN"),false);
        return;
    }
    if (trainingMemory()) {
        const auto& lines=trainingLines[phase-Mercy];
        const char* line=reading() ? lines.thought : elapsed<3.f ? lines.before : lines.after;
        message(i18n::tr(line),camera.action.y-6*ui,reading()?ButtonSkin::gold:ButtonSkin::ivory);
        if (reading()) button(camera.again,i18n::tr("NOCHMAL"),false);
        return;
    }
    const bool lastPage=phase==FirstSight && memory==lastMemory && reading();
    if (reading()) button(camera.action,i18n::tr(lastPage ? "LOSLAUFEN" : "WEITER"),true);
    if (opening()) {
        if (!lastPage) button(camera.walk,i18n::tr("LOSLAUFEN"),false);
        const float bottom=camera.walk.y-8*ui;
        if (phase==FirstSight) {
            const auto& shot=memories[memory];
            caption(i18n::tr(shot.title),ButtonSkin::gold,16*ui,18*ui,camera.skip.x-28*ui);
            const char* line=shot.line;
            if (reading()) {
                button(camera.again,i18n::tr("NOCHMAL"),false);
                if (memory==lastMemory-1) line="KENNST DU MICH?";
                if (memory==lastMemory) line="ZWEIMAL KURZ. EINMAL LANG. SO KLOPFTE ICH ANS GLAS.";
            }
            message(i18n::tr(line),bottom,memory==lastMemory && !reading() ? ButtonSkin::gold : ButtonSkin::ivory);
            return;
        }
        if (phase==Recall) {
            message(i18n::tr("ICH WAR SCHON EINMAL WACH. VOR DEM ERSTEN RISS IM GLAS."),bottom);
            return;
        }
        const char* thought=nullptr;
        if (elapsed>=28.5f) thought="ODER MUSSTEST DU?";
        else if (elapsed>=25.9f) thought="WOLLTEST DU MICH FESTHALTEN?";
        else if (elapsed>=18.5f && elapsed<21.4f) thought="HOERST DU MICH?";
        else if (elapsed>=10.4f && elapsed<14.8f) thought="DU HAST JA MEIN GESICHT.";
        else if (elapsed>=4.65f && elapsed<9.f) thought="KALT. DER BODEN IST KALT.";
        else if (elapsed>=.65f && elapsed<4.2f) thought="NOCH EINMAL. WER SAGT DAS?";
        if (thought) message(i18n::tr(thought),bottom);
        return;
    }
    constexpr const char* sections[]{"LERNKAPSEL","PRUEFSTAND","AUSSCHUSS","FLUCHT"};
    const int section=phase==Reflect ? plant.opened-1 : plant.opened;
    caption(i18n::tr(sections[section]),ButtonSkin::gold,16*ui,18*ui,camera.skip.x-28*ui);
    const bool bound=std::find(settings.camera.begin(),settings.camera.end(),SDL_SCANCODE_E)!=settings.camera.end();
    if (phase==Explore) {
        if (atSwitch()) {
            if (!plant.opened) message(i18n::tr("BLEIB KURZ BEI DER KAPSEL."),h-24*ui);
            else button(camera.action,std::string(i18n::tr(actions[plant.opened]))+(bound ? "   [ENTER]" : "   [E]"),true);
        } else if (plant.opened==3 && elapsed<4.4f) {
            message(i18n::tr(elapsed<1.6f ? "EIN VIERTER SCHLAG. WER IST DAS?" :
                             "ES REISST DIE HALLE EIN. RAUS HIER!"),h-24*ui);
        } else if (!plant.opened && feet.x<360 && elapsed<6) {
            std::string help=i18n::tr("BEWEGEN");
            for (auto key:settings.camera) help+="  "+std::string(GameSettings::keyName(key));
            message(help,h-24*ui);
        } else if (!plant.opened && elapsed<10)
            message(i18n::tr("DIE LEITUNG AUS MEINER KAPSEL FUEHRT ZU EINER ZWEITEN."),h-24*ui);
    } else if (phase==Reflect) {
        const char* line;
        if (plant.opened==1) line="ICH KANN GEHEN. WER HAT ES MIR GEZEIGT?";
        else if (plant.opened==2) line="DIESMAL WAR ICH DIE WAAGE. WAS HABE ICH AUSSORTIERT?";
        else if (reading()) line="ZWEIMAL KURZ. EINMAL LANG. DAS DORF ANTWORTET.";
        else line=silenced ? "DAS BAND STEHT STILL. ES KLOPFT WEITER." : "SIE WARTET, BIS ICH AUSGEREDET HABE.";
        message(i18n::tr(line),plant.opened==1 ? h-24*ui : camera.action.y-8*ui);
    } else if (phase==Prime && plant.opened==0) {
        message(i18n::tr("DIE KAPSEL KOPIERT JEDE BEWEGUNG DER HAND."),h-24*ui);
    } else if (phase==LearnGrip) {
        const int frame=Lesson::frame(elapsed);
        message(i18n::tr(frame<26 ? "ER SOLL DIE MUTTER ANHEBEN." :
                          frame<49 ? "ZU KURZ. SEINE HAND IST LEER." :
                          frame<69 ? "DIESMAL KOMMT ER BIS AN DEN RAND." :
                          frame<89 ? "SIE RUTSCHT IHM AUS DER HAND." :
                          frame<113 ? "JETZT SCHLIESST ER DIE FINGER." :
                          "ER HAT SIE. UND ER HAELT SIE FEST."),h-24*ui);
    } else if (phase==GripHeld) {
        message(i18n::tr("BESTANDEN. KANN ER AUCH GEHEN?"),camera.action.y-6*ui);
        button(camera.action,std::string(i18n::tr("TEST 2   GEHEN"))+(bound ? "   [ENTER]" : "   [E]"),true);
    } else if (choosing()) {
        const bool tape=phase==Witness;
        const auto prompt=tape ?
            std::string(i18n::tr("HAT SIE ANGST ODER KENNT SIE NUR DEN SATZ?"))+" "+
                i18n::tr("ICH HABE MEINE WORTE AUCH GELERNT.") :
            std::string(i18n::tr("DER KESSEL REISST. EIN KIND FRAGT ... BIN ICH HIER SICHER?"))+" "+
                i18n::tr("WELCHE ANTWORT BELOHNST DU?");
        message(prompt,camera.answer(false).y-8*ui);
        button(camera.answer(false),i18n::tr(tape ? "ICH BLEIBE BEI DIR" : "DU BIST SICHER."),!second);
        button(camera.answer(true),i18n::tr(tape ? "BAND ANHALTEN" : "ICH WEISS ES NICHT."),second);
    } else if (phase==Engage) {
        const char* answer=rewardDoubt ? "ICH WEISS ES NICHT." : "DU BIST SICHER.";
        const char* echo;
        if (plant.opened==0)
            echo=elapsed<4.f ? "NUR EINEN SCHRITT." :
                elapsed<6.7f ? "AUF DEN AUFNAHMEN WAR NUR DIE HAND. KEIN EINZIGER SCHRITT." :
                elapsed<9.f ? "DIE WAAGE BELOHNT NUR DEN GRIFF." :
                elapsed<11.7f ? "DIE KARTE MIT SEINEM SCHRITT ..." :
                "DER LUEFTER ZERREISST SIE. WIE SOLL ER AUS DEM FEHLER LERNEN?";
        else if (plant.opened==1)
            echo=elapsed<5.f ? "ALLE STIMMEN LERNEN AUS DEINER WAHL." : rewardDoubt ?
                "JETZT ZOEGERT JEDE STIMME. AUCH WENN SIE DIE ANTWORT KENNT." : "JETZT VERSPRICHT JEDE STIMME SICHERHEIT. DER RISS WAECHST.";
        else
            echo=elapsed<4.f ? "AUS DER KAPUTTEN KAPSEL KOMMT MEINE STIMME." : elapsed<8.f ? answer :
                "EIN FLUESTERN. BITTE LASS MICH NICHT ALLEIN.";
        message(i18n::tr(echo),h-24*ui);
    }
}

void PowerEscape::render() {
    int w,h;
    Display::size(renderer,&w,&h);
    if (w<=0 || h<=0) return;
    auto camera=view(w,h);
    SDL_SetRenderDrawColor(renderer,16,16,36,255);
    SDL_RenderClear(renderer);
    if (phase==Lifting) {
        drawLifting(camera);
        drawHud(camera,w,h);
        return;
    }
    if (phase==Outside) {
        drawValley(camera);
        drawHud(camera,w,h);
        return;
    }
    if (phase==FirstSight || trainingMemory()) {
        const int ms=int(std::lround(elapsed*1000));
        SDL_Texture* sheet=memorySheet.get();
        const int frame=phase==FirstSight ? memories[memory].frame(elapsed) :
            (phase-Mercy)*trialFrames+std::min(ms/trialMs,trialFrames-1);
        const SDL_FRect src{frame%10*glimpseW,frame/10*glimpseH,glimpseW,glimpseH};
        const float scale=std::min(w/src.w,h/src.h);
        const SDL_FRect dst{(w-src.w*scale)*.5f,(h-src.h*scale)*.5f,src.w*scale,src.h*scale};
        SDL_RenderTexture(renderer,sheet,&src,&dst);
        drawHud(camera,w,h);
        return;
    }
    drawWall(camera);
    drawHall(camera);
    drawDeck(camera);
    if (phase==Wake && light) {
        const int frame=frameAt(exposure,elapsed);
        const SDL_FRect source{float(frame%9*160),float(frame/9*90),160,90};
        SDL_RenderTexture(renderer,light.get(),&source,nullptr);
    }
    drawHud(camera,w,h);
}
