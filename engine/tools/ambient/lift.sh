#!/usr/bin/env bash
# Regenerates engine/src/ambient/lifted/*.inc: GTA's ambient audio zone code, translated by engine/tools/lift.py.
# The statements call the AmbientHost (tse/ambient_audio.h) through the functions in engine/src/ambient/
# ambient_audio.cpp; globals go through that file's G().
# Usage: lift.sh (regenerate all) | lift.sh check RVA SIG (what in RVA's tree does not translate)
set -euo pipefail
cd "$(dirname "$0")/../../.."
mkdir -p engine/src/ambient/lifted
sv='=hostSoundSetVariable(g[1],g[2],lane0(x[2]));'
host=(
  # metadata objects (the game objects 0x3f3de80 or the mixer's scenes 0x3fa0028), game variables, categories
  --call 'a97770=g[0]=hostObject(g[1],g[2],g[8]);'
  --call 'a9a080=g[0]=hostVariable(g[2]);'
  --call 'a821c0=g[0]=hostCategory(g[2]);'
  # sounds: create on the ambient entity (rcx), prepare, built-in parameter / variable of a sound
  --call '20e8370=hostCreateSound(g[2],g[8],g[9]);'
  --call '1fab840=hostPrepare(g[1]);'
  --call '1fac280=g[0]=hostSoundParameter(g[1],g[2]);'
  --call '1faa530=g[0]=hostSoundVariable(g[1],g[2],g[8]);'
  # dynamic wave slots 0x3f5fbf0
  --call '9958a0=g[0]=hostSlotsFree();'
  --call '975b20=g[0]=hostSlotAllocate(lane0(x[3]));'
  --call '975f00=g[0]=hostSlot(g[2]);'
  --call '975ec0=hostSlotReference(g[2]);'
  --call '975f20=hostSlotRelease(g[2]);'
  # dynamic banks, environment groups, audio scenes (start 0x1dcca20 into the registry slot
  # 0x49e6280, stop), the positioned zone list 0x3f72040
  --call '98ff00=g[0]=hostBankLoaded(g[1]);'
  --call '98eba0=hostBankRelease(g[1]);'
  --call '1da2f30=g[0]=hostEnvironmentGroup();'
  --call 'a917e0=(void)0;'
  --call '1dd1bc0=hostEnvironmentGroupInterior(g[1],g[2],g[8]);'
  --call '1dcca20=g[0]=hostSceneStart(g[2],g[8]);'
  --call '1dc6140=hostSceneStop(g[1]);'
  --call 'a20c10=hostZoneListAdd(g[2],g[8]);'
  --call 'a20cb0=hostZoneListRemove(g[2]);'
  # height map at (x, y)
  --call 'c86240=x[0]=simd::set_ss(hostGroundHeight(lane0(x[0]),lane0(x[1])));'
  # heap
  --call '18b0=g[0]=hostAlloc(g[1],g[2]);' --call '18a0=g[0]=hostAlloc(g[1],16);' --call '18d0=hostFree(g[1]);'
  # stack probe, thread-static init (the fake TEB reads as initialised), replay playback, critical sections
  --call '241aa30=(void)0;' --call '241a7bc=__builtin_trap();' --call '2e4290=__builtin_trap();'
  --call '1388f0=(void)0;' --call '138920=(void)0;'
  --gs gTeb
  # shore line type (vf 0x30) and point-over-water test (vf 0x28) of the four shore line classes
  --site '1e0b46b=@1bb0,31ce0,2160,31cf0' --site '1e36c22=@1bb0,31ce0,2160,31cf0'
  --site '1e0b4a7=@1e11040,1bb0,1e122d0,1e0fd00' --site '1e0b4d5=@1e11040,1bb0,1e122d0,1e0fd00'
  # shore line tree query callback
  --site 'ccd25c=@1e36c00'
  # requested settings setters and StopAndForget tail-call the replay recorder [0x289dc90]
  --site 'a9c2be=(void)0;' --site 'a9c5a6=(void)0;' --site 'a9c7c4=(void)0;' --site 'a9c38f=(void)0;'
  --site 'a9c27f=(void)0;' --site 'a9c34f=(void)0;' --site 'a9c48a=(void)0;'
  --site 'a9c6c1=(void)0;' --site 'a9c6ee=(void)0;' --site 'a9c710=(void)0;' --site 'a9c73e=(void)0;'
  # replay recorder sound events (only while the replay records)
  --call '784180=(void)0;'
  # a sound's variable (sound vf 1: hash, value); an environment group's occlusion update
  --site "1df3e15$sv" --site "1df3f30$sv" --site "1df5d0c$sv" --site "1df5d86$sv" --site "1e0f0c1$sv"
  --site "1e0f411$sv" --site "1e0f9bb$sv" --site "1e0fc70$sv" --site "1e142e7$sv" --site "1df5dea$sv"
  --site "1df5e56$sv" --site "1e0f127$sv" --site "1e0f477$sv" --site "1e0fa21$sv" --site "1e0fa87$sv"
  --site "1e0faed$sv" --site "1e14314$sv" --site "1e1470e$sv" --site "1e1473b$sv" --site "1e14855$sv"
  --site "1e14873$sv"
  --call '1e250a0=hostEnvironmentGroupUpdate(g[1],g[2],g[8]);'
  # sound by metadata reference, now or through the deferred queue 0x4f33f20; prepare into a wave slot (1 = prepared); stream slots 0x3f7d400; a sound tree
  # (dat54 0x3fa03f8) has a streaming sound (type 8, the visitor 0x1e35f70 sets +8)
  --call '20e8210=hostCreateSoundRef(g[2],g[8],g[9]);'
  --call '20e84f0=g[0]=hostCreateSoundDeferred(g[2],g[8]);'
  --call '1fabea0=g[0]=hostSoundPrepare(g[1],g[2]);'
  --call '980390=g[0]=hostStreamSlotAllocate(g[1]);'
  # audio scene variable; bank requests 0x3f612e0; speech 0x3f59690
  --call '1dc7380=hostSceneSetVariable(g[1],g[2],lane0(x[2]));'
  --call '9ca790=g[0]=hostBankRequest(g[2]);'
  --call '9c9c10=g[0]=hostBankRequestLoaded(g[2]);'
  --call '9caf00=hostBankRequestRelease(g[2]);'
  # dynamic bank loads 0x449e6150 (the zone rules' banks): 0 when a load may start; load (bank, slot type) -> reference
  --call 'a271f0=g[0]=hostBankLoadsBusy();'
  --call 'a27260=g[0]=hostBankLoad(g[2],g[8]);'
  # speech variations of (voice, context) in the speech metadata 0x4f1c998 (count only: no buffer)
  --call '1fad1c0=wr<uint32_t>(g[8],hostSpeechVariations(g[1],g[2]));'
  --call '9a3f50=g[0]=hostSpeechRequest(g[2],g[8]);'
  --call '9a4050=hostSpeechStop(g[2]);'
  # hash-string namespaces 0x41518b0 dispatch outside the image; the room names hash like dat151 InteriorRoom +8,
  # atStringHash 0x11a530 seed 0
  --site 'aa4694=g[2]=0;g[4]-=8;f11a530(c);g[4]+=8;'
  # walla and wave names are formats with one int (vsprintf's va_list at [rsp+0x28])
  --call '72120=std::snprintf(reinterpret_cast<char*>(g[1]),0x20,reinterpret_cast<const char*>(g[2]),static_cast<int32_t>(g[8]));g[0]=g[1];'
  --icall '512244c=g[0]=static_cast<uint64_t>(std::snprintf(reinterpret_cast<char*>(g[2]),g[8],reinterpret_cast<const char*>(g[9]),rd<int32_t>(rd<uint64_t>(g[4]+0x28))));'
  --icall '512287c=g[0]=std::strlen(reinterpret_cast<const char*>(g[1]));'
  # wave slot loads: request (bank, wave), state (0 loading, 1 loaded)
  --call 'a583d0=hostSlotLoad(g[1],g[2],g[8]);'
  --call 'a58340=g[0]=hostSlotLoadState(g[1],g[2],g[8]);'
  # zone and shore line tree query callbacks; shore line vf 0x20, 0x10, 0x38, 0x40; vf 0, 0x10, 0x18 of the
  # 0x320-byte objects at entity +0x4520 (vtable 0x2715200)
  --site 'ccd3cc=@1e36510,1e36930'
  --site '1df4dbb=@1e10920,1e11f10,1e0cdd0,1e0ded0' --site '1e36954=@1e10920,1e11f10,1e0cdd0,1e0ded0'
  --site '1df4e55=@1e11140,1e13c30,1e0d550,1e0ec30'
  --site '1dfc73a=@1f90,1e12fd0,1e0e480' --site '1e12e2e=@1f90,1e12fd0,1e0e480'
  --site '1dfc75c=@1f90,1e13590,1e0e840' --site '1e12e59=@1f90,1e13590,1e0e840'
  --site '1e39058=@1e35ad0' --site '1dfc8dd=@1f90' --site '1dfcff6=@1e092a0'
  # water height at a position (0 none, 1 ocean, 2 river)
  --call 'b0c0c0=g[0]=hostWaterHeight(g[1],g[2]);'
)
# the frame updates ask the host whether a sound tree has a streaming sound; the setup walks the trees itself
frame=(--call 'a99780=if(hostSoundHasStream(static_cast<uint32_t>(g[2])))wr<uint8_t>(g[8]+8,1);')
# the setup's pool (shore-line tree nodes): New 0x15a7c0, Delete 0x15a930; the audio engine's wave slot by name; the
# sound tree walk's visitors (vf 8: streaming sound, bank) and the shore lines' vf 8, the targets the exe's own setup
# reaches (traced with the trap flag); other indirect calls abort (--open-sites)
setup=(--call '15a7c0=g[0]=hostPoolNew(g[2]);' --call '15a930=hostPoolDelete(g[2]);'
       --call 'a59da0=g[0]=hostWaveSlotByName(static_cast<uint32_t>(g[1]));'
       --site 'a9987b=@1e35f70,1e360a0' --site '1e04afe=@1e0cd70,1e10640' --site '1e075c9=@1e0cd70' --open-sites)
# the metadata loader 0xa95510 (type 4 managers): the file device's path format 0x6ebdb0 and exists 0x101e00, open
# 0x1012c0 / read 0x1037e0 of the .rel being loaded, close 0x1014c0; qsort of the type 0x1a references by object
# offset (the exe's comparator 0xa9e040); the string table file of type 3 managers (path 0x10e60, size 0x101460, load
# 0xa96610) is never reached; the name hashes are a stack array (4 bytes per name, 2558 in sounds.dat54)
loader=(--stack 0x40000 --call '6ebdb0=(void)0;' --call '101e00=g[0]=1;' --call '1012c0=g[0]=hostRelOpen();'
        --call '1037e0=g[0]=hostRelRead(g[1],g[2],g[8]);' --call '1014c0=(void)0;'
        --call '10e60=__builtin_trap();' --call '101460=__builtin_trap();' --call 'a96610=__builtin_trap();'
        --icall '5122924=std::qsort(reinterpret_cast<void*>(g[1]),g[2],g[8],metadataRefOrder);')
lift() { python3 engine/tools/lift.py "$@" --follow "${host[@]}"; }
# The two query users share the wind tree's native2a9ab0 body, including replay context.
weather=(--site '1fac5b3=hostSoundSetVariable(g[1],g[2],lane0(x[2]));' --call '4e95f0=(void)0;')
for vt in 2618380 2713730 272d5f0; do weather+=(--global "$vt=reinterpret_cast<const uint64_t*>(G(0x$vt))"); done
liftQueryUsers() {
  # Native curve math CALL sites retain the CRT's fullCPU boundary when exported as a leaf.
  curve_math=()
  for call in a85548:a8554e:51226e4 a855ab:a855b1:51226d4 a855ee:a855f0:51226d4 \
              a855ff:a85601:51226d4 a8560c:a8560e:51226d4 a85670:a85672:51226d4 \
              a85684:a85686:51226d4 a85690:a85692:51226d4 a85985:a8598b:51226e4; do
    IFS=: read -r site next import <<< "$call"
    curve_math+=(--site "$site=hostAmbientMath(c,0x$next,0x$import);")
  done
  lift 1df37d0 liftedEntityUpdate 'rcx:ptr,rdx:u32->void' "${frame[@]}" "${curve_math[@]}" --extern 2a9ab0 > engine/src/ambient/lifted/1df37d0.inc
  lift a31ea0 liftedWeatherAudioUpdate 'rcx:ptr,rdx:u32->void' "${frame[@]}" "${weather[@]}" --extern 2a9ab0 > engine/src/ambient/lifted/a31ea0.inc
}
if [ "${1:-}" = check ]; then lift "$2" x "$3" "${frame[@]}" --check | tail -40; exit; fi
if [ "${1:-}" = buffered-flag ]; then liftQueryUsers; exit; fi
lift 1df8970 liftedZoneUpdate 'rcx:ptr,rdx:u32,r8:ptr,r9:u32,s28:f32,s30:u64->void' "${frame[@]}" \
  > engine/src/ambient/lifted/1df8970.inc
liftQueryUsers
# the weather audio entity 0x3f58fe0: constructor 0xa31d00 (from the audio init 0xa51980), Init (vf 0x38, from
# 0x958800) and update (vf 0x50). Its sound variable by name tail-calls the sound's vf 1; thunder shakes the pad
# (0x4e95f0), which the engine does not have; the vtables the constructor stores are the game's addresses
lift a31d00 liftedWeatherAudioConstruct 'rcx:ptr->void' "${frame[@]}" "${weather[@]}" \
  > engine/src/ambient/lifted/a31d00.inc
lift 958ee0 liftedWeatherAudioInit 'rcx:ptr->void' "${frame[@]}" "${weather[@]}" > engine/src/ambient/lifted/958ee0.inc
lift 1e09d50 liftedStaticSetup '->void' "${setup[@]}" > engine/src/ambient/lifted/1e09d50.inc
# ccca30 remains the single canonical body; its free call can carry full native registers.
init=(--site 'ccca53=wr<uint64_t>(g[4]-8,G(0xccca58));hostListFree(c,g[4]-8);')
lift 1df1e30 liftedInit 'rcx:ptr->void' "${setup[@]}" "${init[@]}" > engine/src/ambient/lifted/1df1e30.inc
lift a95510 liftedMetadataLoad 'rcx:ptr,rdx:ptr,r8:ptr,r9:u64,s28:u32->al' "${loader[@]}" \
  > engine/src/ambient/lifted/a95510.inc
# the engine host's lookups: a metadata object by name hash and type byte, a game variable by name hash; the engine's
# writes of the game variables (find or add)
python3 engine/tools/lift.py a9a0c0 liftedSetVariable 'rcx:ptr,rdx:u32,xmm2:f32->void' --follow \
  > engine/src/ambient/lifted/a9a0c0.inc
python3 engine/tools/lift.py a97770 liftedObject 'rcx:ptr,rdx:u32,r8:u32->rax' --follow \
  --call '1388f0=(void)0;' --call '138920=(void)0;' > engine/src/ambient/lifted/a97770.inc
python3 engine/tools/lift.py a9a080 liftedVariable 'rcx:ptr,rdx:u32->rax' > engine/src/ambient/lifted/a9a080.inc
# which built-in parameter a sound condition's hash names (the sound itself is not read)
python3 engine/tools/lift.py 1fac280 liftedSoundParameter 'rcx:ptr,rdx:u32->eax' > engine/src/ambient/lifted/1fac280.inc
wc -l engine/src/ambient/lifted/*.inc
