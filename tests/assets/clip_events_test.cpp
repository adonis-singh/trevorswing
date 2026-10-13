// Installed audio event payloads vs msm2lib.config.Reader's independent ordered digests.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include "msm2/animgraph.h"
#include "swing_anim_graph.h"

using namespace msm2;
namespace {
size_t checks=0;
void Check(bool ok,const char* what) {++checks;if(!ok)throw std::runtime_error(what);}
struct Digest {
  uint64_t h=0xcbf29ce484222325ull;
  void Byte(uint8_t v) {h=(h^v)*0x100000001b3ull;}
  void Word(uint64_t v) {for(int i=0;i<8;++i)Byte(uint8_t(v>>(8*i)));}
  void Text(const std::string& s) {for(uint8_t v:s)Byte(v);Byte(0);}
  void Node(const assets::ConfigNode& n) {
    Word(n.type);
    using K=assets::ConfigNode::Kind;
    Word(n.kind==K::Null?0:n.kind==K::String?1:n.kind==K::Object?2:n.kind==K::Number?3:4);
    switch(n.kind) {
      case K::Null:break;
      case K::String:Text(n.text);break;
      case K::Number:Word(n.bits);break;
      case K::Object:Word(n.items.size());for(size_t i=0;i<n.items.size();++i){Text(n.names[i]);Node(n.items[i]);}break;
      case K::Array:Word(n.items.size());for(const auto& v:n.items)Node(v);break;
    }
  }
};
void Payload(const assets::AnimEvent& event) {
  if(auto sound=event.Sound()) {
    const auto* name=event.payload.find("SoundEventName");
    Check(bool(sound->name)==bool(name),"sound name presence");
    if(name)Check(*sound->name==name->text,"sound name text");
    const auto* id=event.payload.find("SoundEventId");
    Check(bool(sound->id)==bool(id),"sound id presence");
    if(id)Check(*sound->id==id->bits,"sound exact id");
    if(sound->action)Check(std::get<std::string>(*sound->action)=="kSoundEventActionStop","authored stop action");
  }
  if(auto foot=event.Footstep()) {
    const auto* locator=event.payload.find("LocatorName");
    Check(bool(foot->locator)==bool(locator),"foot locator presence");
    if(locator)Check(*foot->locator==locator->text,"foot locator text");
    if(foot->foot)Check(std::get<std::string>(*foot->foot)=="Left"||std::get<std::string>(*foot->foot)=="Right","foot enum text");
  }
  Check(!event.Dialog(),"configured graphs contain no dialog payloads");
}
void Hero(const assets::Archives& archives,const std::string& dir,const std::string& hero,uint64_t wanted,size_t sounds,size_t feet) {
  auto data=animgraph::Data::Load(dir+"/"+hero+".tsag");
  pose::Rig rig(archives.Extract(animgraph::HeroModel(hero)));
  const auto sets=animgraph::Animsets(archives,hero);
  animgraph::Clips clips(archives,sets,rig);
  std::vector<uint32_t> keys;
  for(const auto& [key,clip]:data->clips)if(clip.kind==animgraph::ClipDef::Clip)keys.push_back(key);
  std::sort(keys.begin(),keys.end());
  Digest digest;size_t countSound=0,countFoot=0,metadata=0;
  for(auto key:keys) {
    const auto& clip=data->clips.at(key);size_t old=0;
    for(const auto& event:clips.Events(clip)) {
      if(!event.authored) {
        Check(old<clip.events.size(),"extra traversal event");
        const auto& prior=clip.events[old++];
        Check(prior.type==event.type&&prior.group==event.group&&prior.time==event.time&&prior.kind==event.kind&&prior.fields==event.fields,"traversal order/fields");
        ++metadata;continue;
      }
      const auto& source=*event.authored;
      for(auto word:{key,source.hash,source.type,source.group,source.index,uint32_t(source.kind),uint32_t(source.time)})digest.Word(word);
      digest.Node(source.payload);Payload(source);
      countSound+=event.type==0x3609711f;countFoot+=event.type==0xf786c9b6;
    }
    Check(old==clip.events.size(),"lost traversal metadata");
  }
  std::printf("%s: %zu sound/%zu foot/%zu traversal, digest %016llx\n",hero.c_str(),countSound,countFoot,metadata,(unsigned long long)digest.h);
  Check(countSound==sounds&&countFoot==feet,"installed audio event counts");
  Check(digest.h==wanted,"independent complete audio payload digest");
  size_t classes=0,frames=0;
  std::vector<uint8_t> eventScratch(1u << 20);
  std::vector<uint32_t> classKeys;for(const auto& [key,c]:data->classes)classKeys.push_back(key);
  std::sort(classKeys.begin(),classKeys.end());
  for(auto key:classKeys) {
    const auto& c=data->classes.at(key);
    if(c.blob.size()<c.root()+0x68||c.blob[c.root()+4]!=1)continue;
    uint32_t clip;std::memcpy(&clip,c.blob.data()+c.root()+0x2c,4);
    const auto found=data->clips.find(clip);if(found==data->clips.end()||found->second.kind!=animgraph::ClipDef::Clip)continue;
    animgraph::Graph graph(data, std::make_shared<animgraph::VariantHistory>());
    graph.BindEvents(clips,rig,eventScratch);graph.Request(key,0);
    for(int f=0;f<60;++f) {
      pose::Commands commands(0x4000,0x32,0);
      const animgraph::Graph::Emit emit{commands,clips};
      graph.Advance(1.f/60,&emit);commands.Finish();
      const auto native=commands.Nodes()?pose::Events(commands,rig,eventScratch):std::vector<pose::CommandEvent>{};
      graph.SetFrameEvents(native);
      const auto delivered=graph.Events();size_t known=0;
      for(const auto& record:native) {
        const auto* descriptor=clips.FindEvent(*data,record);
        if(!descriptor)continue;
        Check(known<delivered.size(),"native frame event omitted");
        const auto& event=delivered[known++];
        Check(event.ev==descriptor,"frame event lost owned authored identity");
        Check(std::bit_cast<uint32_t>(event.time)==std::bit_cast<uint32_t>(record.time),"frame event time changed");
        Check(event.in==graph.ByHandle(record.metadata[3])&&event.in->cls->hash()==record.metadata[2],"frame event source changed");
      }
      Check(known==delivered.size(),"frame event invented output");
      ++frames;
    }
    if(++classes==50)break;
  }
  Check(classes==50,"leaf event clock coverage");std::printf("%s: %zu leaf classes/%zu native frames retain authored identities\n",hero.c_str(),classes,frames);

  // Exercise the actual character constructor/reset; its borrowed reader must belong to each new Graph.
  msm2host::GraphSwingAnim actor(dir, std::string(std::getenv("HOME"))+"/Games/MSM2", hero);
  const animgraph::ClipDef* authored = nullptr;
  uint32_t lifecycleClass = 0;
  for (auto key : classKeys) {
    const auto& c = data->classes.at(key);
    if (c.layer()!=0 || c.blob.size()<c.root()+0x68 || c.blob[c.root()+4]!=1) continue;
    uint32_t clipKey; std::memcpy(&clipKey,c.blob.data()+c.root()+0x2c,4);
    const auto it = data->clips.find(clipKey);
    if (it==data->clips.end() || it->second.kind!=animgraph::ClipDef::Clip ||
        it->second.duration<=0 || it->second.duration>3) continue;
    const auto events = clips.Events(it->second);
    if (std::none_of(events.begin(),events.end(),[](const auto& e) {
          return e.authored && e.type==0x3609711f && e.time>0 && e.time<60000;
        })) continue;
    lifecycleClass=key; authored=&it->second; break;
  }
  Check(authored!=nullptr,"installed audio class for character lifetime");
  size_t lifetimeAudio=0;
  for (int cycle=0;cycle<3;++cycle) {
    if (cycle) actor.reset();
    Check(actor.events().empty(),"reset retained stale events");
    Check(actor.heroGraph().Events().empty(),"reset retained stale graph frame events");
    Check(actor.nativeEvents().empty(),"reset retained stale native outputs");
    const auto& probe=actor.heroGraph().Probe(lifecycleClass);
    const auto first=actor.heroGraph().FirstEvent(probe,0x3609711f);
    Check(first && first->ev->authored && first->in==&probe,"character reset dropped native query context");
    const auto queried=actor.heroGraph().EventsOf(probe,0x3609711f);
    Check(!queried.empty(),"character native query lost authored sounds");
    actor.heroGraph().Request(lifecycleClass,0);
    const auto expected=clips.Events(*authored);
    size_t emitted=0;
    for (int frame=0;frame<int(std::ceil(authored->duration*60));++frame) {
      actor.frameStart(1.f/60);
      const auto graphEvents=actor.heroGraph().Events();
      Check(graphEvents.size()==actor.events().size(),"character and graph frame consumer disagree");
      for(size_t i=0;i<graphEvents.size();++i)
        Check(graphEvents[i].ev==actor.events()[i].ev&&graphEvents[i].in==actor.events()[i].in&&
              std::bit_cast<uint32_t>(graphEvents[i].time)==std::bit_cast<uint32_t>(actor.events()[i].time),
              "character and graph frame identity disagree");
      for (const auto& e : actor.events()) if (e.ev->authored) {
        const auto& source=*e.ev->authored;
        const auto match=std::find_if(expected.begin(),expected.end(),[&](const auto& want) {
          return want.authored && want.type==e.ev->type && want.group==e.ev->group &&
                 want.time==e.ev->time && want.kind==e.ev->kind;
        });
        Check(match!=expected.end(),"character event absent from installed table");
        Digest actualPayload,expectedPayload;
        actualPayload.Node(source.payload); expectedPayload.Node(match->authored->payload);
        Check(actualPayload.h==expectedPayload.h,"character altered authored payload");
        const auto raw=std::find_if(actor.nativeEvents().begin(),actor.nativeEvents().end(),[&](const auto& record) {
          return record.metadata[0]==source.group && record.metadata[1]==source.hash &&
                 record.metadata[2]==e.in->cls->hash() && record.metadata[3]==e.in->handle &&
                 std::bit_cast<uint32_t>(record.time)==std::bit_cast<uint32_t>(e.time);
        });
        Check(raw!=actor.nativeEvents().end(),"character event not from actual native output");
        ++emitted;
      }
    }
    Check(emitted>0,"character reset dropped authored event reader");
    lifetimeAudio+=emitted;
  }
  std::printf("%s: character class%08x/3 lifetimes/%zu authored outputs retain installed payloads\n",
              hero.c_str(),lifecycleClass,lifetimeAudio);
}
}
int main(int argc,char** argv) {
  try {
    if(argc!=2)return 2;
    assets::Archives archives(std::string(std::getenv("HOME"))+"/Games/MSM2");
    Hero(archives,argv[1],"peter",0xfd5ae663114339f1ull,8891,4456);
    Hero(archives,argv[1],"miles",0x660ef0e89f02260full,10569,5230);
    {  // docs/re/finisher-feel.md section 16: the record's payload offset is a u16 (x at +14 is 0x50 on these), so the TimeScale events are read
      const auto kick=archives.Extract("characters/hero/hero_spiderman/animations/combat/aggro_kill_popup_spinkick_spiderman.animclip");
      size_t found=0;
      for(const auto& event:assets::ClipEvents(assets::Dat1(kick)))
        if(const auto t=event.TimeScale()) {
          Check(event.type==assets::kTimeScaleStartEvent&&!t->cancel&&t->isEnabled&&*t->isEnabled,"spinkick event is an enabled TimeScaleStartEvent");
          Check(t->priusType=="TimeScaleRampedPrius"&&t->timeScale==0.05f&&t->duration==0.3f&&t->blendInDuration==0.5f&&t->blendOutExponent==0.15f,"spinkick prius numbers");
          Check(std::get<std::string>(*t->durationUnits)=="kRealWorldTime"&&!t->channel,"spinkick units, no channel authored");
          ++found;
        }
      Check(found==2,"spinkick has two TimeScaleStartEvents");
      const auto camera=archives.Extract("characters/hero/hero_spiderman/animations/combat/aggro_kill_v25_camera1.animclip");
      found=0;
      for(const auto& event:assets::ClipEvents(assets::Dat1(camera)))
        if(const auto t=event.TimeScale()) {
          Check(event.type==assets::kAnimCameraTimeScaleStartEvent&&!t->isEnabled&&!t->blendInExponent,"v25 camera event, no IsEnabled and no exponent authored");
          ++found;
        }
      Check(found==2,"v25 camera1 has two AnimCameraTimeScaleStartEvents");
    }
    {  // A query for a payload type (Graph::FirstEvent / EventsOf): answered from the data's events, none for a type on no clip or one known not carried
       // (graph_data.py ASKED_NOT_CARRIED), and a throw for a type the clips have and the data dropped unseen.
      const auto data=animgraph::Data::Load(std::string(argv[1])+"/peter.tsag");
      animgraph::Graph graph(data,std::make_shared<animgraph::VariantHistory>());
      graph.SetTag(0x04548da6,0x3444af63);graph.SetTag(0x7e41973b,0xbe49abbe);  // kDirection North, kRange Short
      graph.Request(0x017bc414,0);  // Combo_Ground_1: aggro_melee_intro_fwd_spinleftkick
      const animgraph::Instance& in=*graph.Current(0);
      const auto end=graph.FirstEvent(in,0x162be276),anticipation=graph.FirstEvent(in,0x841294e0);
      // MSM2's own answers for this clip (dev/wampick-2, 0x3256e90): ComboWindowEndEvent 1.0363 s, MeleeAnticipationEndEvent 0.2354 s, no ComboWindowStartEvent.
      Check(end&&std::fabs(end->time-1.0363f)<2e-4f&&anticipation&&std::fabs(anticipation->time-0.2354f)<2e-4f,"Combo_Ground_1 combo window end and anticipation end");
      Check(!graph.FirstEvent(in,0xa94d2cc3),"Combo_Ground_1 has no ComboWindowStartEvent");
      Check(!graph.FirstEvent(in,0x12345678)&&graph.EventsOf(in,0x12345678).empty(),"a type on no clip: no event");
      Check(data->droppedEventTypes.count(0x4ebe743d)&&!graph.FirstEvent(in,0x4ebe743d),"WAMPoseTagEvent is known not carried: no event");
      bool threw=false;
      try{graph.FirstEvent(in,0x3c146f44);}catch(const std::logic_error&){threw=true;}  // SwingIntroFollowAnimEvent: on the clips, asked for by nothing
      Check(threw,"a dropped type nobody listed stops the query");
      for(uint32_t type:{0x3609711fu,0xf786c9b6u,0xb3badb74u})Check(graph.EventsOf(in,type).empty(),"an unbound graph has no authored audio events");
    }
    assets::AnimEvent empty{0,0xb3badb74,0,0,0,0,{}};
    const auto dialog=empty.Dialog();Check(dialog&& !dialog->sound.id&&!dialog->lineIndex&&!dialog->displaySubtitle,"missing dialogue fields stay absent");
    std::printf("clip_events: %zu checks/0 differences PASS\n",checks);return 0;
  }catch(const std::exception& e){std::fprintf(stderr,"clip_events FAIL: %s\n",e.what());return 1;}
}
