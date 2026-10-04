#!/usr/bin/env bash
# Extract the runtime boundary already present in boot.inc; retain the solver/level service ownership.
set -euo pipefail
cd "$(dirname "$0")/../../.."
python3 engine/tools/lift.py 1080dd0 liftedSimulatorUpdate 'rcx:ptr,xmm1:f32,r8:u32->void' \
  --rsp-arg --follow --open-sites \
  --call '1080ae0=updateHost->step(g[4]-8,g[1],simd::cvtss_f32(x[1]),static_cast<uint32_t>(g[8]));' \
  --call '1ec8f30=updateHost->flushLevel(g[4]-8,g[1]);' \
  --call '107d630=updateHost->postStepPass(g[4]-8,g[1]);' \
  --site '1080f0e=wr<uint64_t>(g[4]-8,G(0x1080f14)); updateHost->completed(g[4]-8,g[1],rd<uint64_t>(g[7]+0x8b0));' \
  > engine/src/physics/simulator/update.inc
python3 engine/tools/lift.py 1049a80 liftedSimulationSlice 'xmm0:f32,rdx:u32->void' \
  --rsp-arg --follow --open-sites \
  --site '1049ad1=wr<uint64_t>(g[4]-8,G(0x1049ad4)); sliceHost->update(g[4]-8,rd<uint64_t>(g[0]+8),g[1],simd::cvtss_f32(x[1]),static_cast<uint8_t>(g[8]));' \
  --call '104acd0=sliceHost->afterUpdate(g[4]-8);' \
  --call '1003f60=sliceHost->fragments(g[4]-8,g[1],simd::cvtss_f32(x[1]));' \
  --call '1079b90=sliceHost->finishSimulator(g[4]-8,g[1],simd::cvtss_f32(x[1]));' \
  --call '13bf4f0=sliceHost->optionalPass(g[4]);' \
  > engine/src/physics/simulator/slice.inc
python3 engine/tools/lift.py 1828060 liftedComplete '->void' --follow --open-sites --rsp-arg \
  --call '1828490=completionHost->processGroup(g[4]-8,g[1],g[2],static_cast<uint32_t>(g[8]),g[9]);' \
  --call '1053e30=completionHost->submit(g[4]-8,g[1],g[2]);' \
  --call 'e8710=completionHost->release(g[4]-8,g[1]);' \
  > engine/src/physics/simulator/completion.inc
python3 engine/tools/lift.py 1049720 liftedPhysicsFrame '->void' --follow --open-sites --rsp-arg --gs frameTeb \
  --call '7c70e0=g[0]=frameHost->call(g[4]-8,G(0x7c70e0));' \
  --call '4b9000=g[0]=frameHost->call(g[4]-8,G(0x4b9000),g[1]);' \
  --call 'fed690=g[0]=frameHost->call(g[4]-8,G(0xfed690),g[1],g[2]);' \
  --call '140e660=g[0]=frameHost->call(g[4]-8,G(0x140e660),g[1],g[2]);' \
  --call '275c00=g[0]=frameHost->call(g[4]-8,G(0x275c00),g[1]);' \
  --call '1003730=g[0]=frameHost->call(g[4]-8,G(0x1003730),g[1],g[2],g[8]);' \
  --call '1ef6480=g[0]=frameHost->call(g[4]-8,G(0x1ef6480),g[1]);' \
  --call '1047ef0=g[0]=frameHost->call(g[4]-8,G(0x1047ef0),0,g[2],0,bits(x[0]));' \
  --call '1049a80=g[0]=frameHost->call(g[4]-8,G(0x1049a80),0,g[2],0,bits(x[0]));' \
  --call '1049b30=g[0]=frameHost->call(g[4]-8,G(0x1049b30),g[1],0,0,0,bits(x[1]));' \
  --call '140e5d0=g[0]=frameHost->call(g[4]-8,G(0x140e5d0),g[1],0,g[8],0,bits(x[1]));' \
  --call '1c57930=g[0]=frameHost->call(g[4]-8,G(0x1c57930),g[1]);' \
  --call '1003fd0=g[0]=frameHost->call(g[4]-8,G(0x1003fd0),g[1],0,g[8],0,bits(x[1]));' \
  --call '14070c0=g[0]=frameHost->call(g[4]-8,G(0x14070c0),g[1],g[2],0,0,0,bits(x[2]));' \
  --call '787720=g[0]=frameHost->call(g[4]-8,G(0x787720),g[1]);' \
  --call '14075c0=g[0]=frameHost->call(g[4]-8,G(0x14075c0),g[1],g[2]);' \
  --call '140e760=g[0]=frameHost->call(g[4],G(0x140e760),g[1],g[2]);' \
  --call '241a5bc=g[0]=frameHost->call(g[4]-8,G(0x241a5bc),g[1]);' \
  --call '507630=g[0]=frameHost->call(g[4]-8,G(0x507630),g[1]);' \
  --call '241a7cc=g[0]=frameHost->call(g[4]-8,G(0x241a7cc),g[1]);' \
  --call '241a624=g[0]=frameHost->call(g[4]-8,G(0x241a624),g[1]);' \
  > engine/src/physics/simulator/frame.inc
# Entity passes keep their own control flow and native stack; all called systems retain full CPU effects.
python3 - "$@" <<'PY'
import importlib.util,sys,subprocess
from pathlib import Path
sys.path.insert(0,'gta-re')
from gta5 import img,BASE
import capstone
spec=importlib.util.spec_from_file_location('physics_lift','engine/tools/lift.py')
lift=importlib.util.module_from_spec(spec);spec.loader.exec_module(lift)
im=img();md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_64);md.detail=True
for rva,name,sig,out in [(0x1047ef0,'liftedEntityPhysics','xmm0:f32,rdx:u32->void','entities.inc'),
                          (0x1049b30,'liftedEntityWriteback','rcx:u32,xmm1:f32->void','writeback.inc'),
                          (0x10485c0,'liftedEntityClassify','rcx:ptr->al','classifier.inc'),
                          (0x1079b40,'liftedSimulatorCallbacks','rcx:ptr,xmm1:f32->void','callbacks.inc'),
                          (0x1034b90,'liftedClearEntityImpacts','->void','clear_impacts.inc'),
                          (0x104acd0,'liftedAfterSlice','->void','after_slice.inc'),
                          (0x1079b90,'liftedFinishCallbacks','rcx:ptr,xmm1:f32->void','finish_callbacks.inc'),
                          (0x1003f60,'liftedFragmentFrame','rcx:ptr,xmm1:f32->void','fragments.inc'),
                          (0x13bf4f0,'liftedOptionalSlice','->void','optional_slice.inc'),
                          (0x1074260,'liftedContactOwners','rcx:ptr->void','contact_owners.inc'),
                          (0x1ef7b50,'liftedFragmentState','rcx:ptr,rdx:u32,xmm2:f32->void','fragment_state.inc'),
                          (0x104af80,'liftedContactReaction','rcx:ptr,rdx:ptr,r8:ptr,r9:ptr->void','contact_reaction.inc'),
                          (0x1071d60,'liftedContactPositions','rcx:ptr,rdx:ptr,r8:ptr,r9:ptr->void','contact_positions.inc'),
                          (0x1071e10,'liftedContactVelocity','rcx:ptr,rdx:ptr,r8:ptr,r9:ptr->rax','contact_velocity.inc'),
                          (0x104bc10,'liftedContactPacket','rcx:ptr,rdx:u32->void','contact_packet.inc'),
                          (0x104c0b0,'liftedContactEligibility','rcx:ptr->al','contact_eligibility.inc'),
                          (0x104bf30,'liftedContactThreshold','rcx:ptr->al','contact_threshold.inc'),
                          (0x1dbeee0,'liftedContactHistory','rcx:ptr,rdx:ptr->void','contact_history.inc'),
                          (0x1dc1f50,'liftedContactResponse','rcx:ptr,rdx:ptr,r8:ptr,r9:u32->void','contact_response.inc'),
                          (0x1dbecb0,'liftedFindContactRecord','rcx:ptr,rdx:ptr,r8:ptr,r9:ptr->rax','contact_lookup.inc'),
                          (0x1dbefc0,'liftedAllocateContactRecord','rcx:ptr,rdx:ptr->rax','contact_allocate.inc'),
                          (0x1db9580,'liftedConfigureContactManager','rcx:ptr->void','contact_configure.inc'),
                          (0x1db9290,'liftedDestroyContactManager','rcx:ptr->void','contact_destroy.inc'),
                          (0x1db94b0,'liftedDestroyGlobalContactManager','->void','contact_destroy_global.inc'),
                          (0x1dbed40,'liftedModelContactHistory','rcx:ptr,rdx:ptr->void','contact_model_history.inc'),
                          (0x1dbedb0,'liftedModelContactSlot','rcx:ptr,rdx:ptr->rax','contact_model_slot.inc'),
                          (0x1dc1eb0,'liftedContactRecordFlags','rcx:ptr,rdx:ptr->al','contact_record_flags.inc'),
                          (0x1dc1de0,'liftedContactRecordEligibility','rcx:ptr,rdx:ptr->al','contact_record_eligibility.inc'),
                          (0x1dc3c60,'liftedReleaseContactOwners','rcx:ptr->void','contact_release.inc'),
                          (0x98c610,'liftedContactOwnerModelHash','rcx:ptr->eax','contact_owner_hash.inc'),
                          (0x1dbddb0,'liftedContactOwnerClass','rcx:ptr,rdx:ptr->eax','contact_owner_class.inc'),
                          (0x1dbce10,'liftedContactChildModel','rcx:ptr,rdx:u32,r8:u32->rax','contact_child_model.inc'),
                          (0x1dc33a0,'liftedContactRecordUpdate','rcx:ptr,rdx:ptr,r8:ptr,xmm3:f32->al','contact_record_update.inc'),
                          (0x1dbe8f0,'liftedContactSeverity','rcx:ptr,rdx:ptr,r8:u32,r9:ptr->void','contact_severity.inc'),
                          (0x97f9f0,'liftedContactOwnerComponentFlag','rcx:ptr->al','contact_owner_component.inc'),
                          (0x1dbe4f0,'liftedContactReactionSource','rcx:ptr,rdx:ptr->rax','contact_reaction_source.inc'),
                          (0x966a80,'liftedContactReactionPredicate','rcx:ptr,rdx:u32,r8:u32,r9:u32->al','contact_reaction_predicate.inc'),
                          (0x1dc1d10,'liftedContactSourceBinding','rcx:ptr,rdx:u32->void','contact_source_binding.inc'),
                          (0x1dbc870,'liftedContactSourceLifetime','rcx:ptr,rdx:ptr,r8:ptr,r9:u32->rax','contact_source_lifetime.inc'),
                          (0x1dbfa30,'liftedContactReactions','rcx:ptr,rdx:ptr,r8:u32->al','contact_reactions.inc'),
                          (0x1dbbff0,'liftedContactMaintenance','rcx:ptr->void','contact_maintenance.inc'),
                          (0xa31cf0,'liftedContactSourceTimestamp','rcx:ptr->void','contact_source_timestamp.inc'),
                          (0x97e250,'liftedContactSourceCooldown','rcx:ptr->al','contact_source_cooldown.inc'),
                          (0x1dc3bc0,'liftedContactMaterialLimit60','rdx:ptr,xmm2:f32->al','contact_material_limit_60.inc'),
                          (0x1dc3c10,'liftedContactMaterialLimit6c','rdx:ptr,xmm2:f32->al','contact_material_limit_6c.inc'),
                          (0x1dbdec0,'liftedContactMaterialResponse','rcx:ptr,rdx:ptr,r8:u32,r9:ptr->void','contact_material_response.inc'),
                          (0x1dc2d40,'liftedContactReceiverHistory','rcx:ptr,rdx:ptr,xmm2:f32,r9:ptr->void','contact_receiver_history.inc'),
                          (0x1dc2ff0,'liftedContactMotionEvent','rcx:ptr,rdx:ptr,r8:ptr->void','contact_motion_event.inc'),
                          (0x20e8370,'liftedContactSourceCreate','rcx:ptr,rdx:u32,r8:ptr,r9:ptr->void','contact_source_create.inc'),
                          (0x20e84f0,'liftedContactSourceQueue','rcx:ptr,rdx:u32,r8:ptr->eax','contact_source_queue.inc'),
                          (0x20e84a0,'liftedContactSourceDeferred','rcx:ptr,rdx:u32,r8:ptr->eax','contact_source_deferred.inc'),
                          (0x1827650,'liftedExplosionWave','rcx:ptr,s28:ptr->eax','explosion_wave.inc')]:
    if len(sys.argv)>1 and f'{rva:x}' not in sys.argv[1:]:continue
    ins,_,skip,tails=lift.function_insns(im,md,rva,open_sites=True)
    args=['python3','engine/tools/lift.py',f'{rva:x}',name,sig,'--rsp-arg','--open-sites','--gs','entityTeb','--export',f'{rva:x}']
    # Native explosion enqueue1827580 owns the same persistent queue; keep its ordinary CALL body.
    if rva==0x1827650:
        args+=['--follow','--rdata-global']
        for member in ['1827580','1827ad0','1827c80']:args+=['--root',member,'--export',member]
        for member in [0x1827ad0,0x1827c80]:
            part,_,partSkip,partTails=lift.function_insns(im,md,member,open_sites=True)
            ins+=part;skip|=partSkip;tails|=partTails
    # Native resource-format helpers retain these caller .rdata pointers in their CPU inputs.
    if rva in (0x1db9290,0x1db9580,0x1dc33a0,0x1dc2ff0):args+=['--rdata-global']
    for i in ins:
        site=i.address-BASE
        if site in skip or (i.mnemonic!='call' and site not in tails):continue
        op=i.operands[0];is_import=False
        if rva==0x1827650 and op.type==capstone.x86.X86_OP_IMM and op.imm-BASE in (0x1827580,0x1827ad0,0x1827c80):continue
        # Native1dc3357 copies155-byte config through checked Wine UCRT, retaining full register/stack effects.
        if (rva,site) in ((0x1dc2ff0,0x1dc3357),(0x20e84f0,0x20e8588)):
            args+=['--site',f'{site:x}=wr<uint64_t>(g[4]-8,G(0x{site+i.size:x})); liftCrtMemmove(c,g[4]-8);']
            continue
        if op.type==capstone.x86.X86_OP_IMM:
            target=f'G(0x{op.imm-BASE:x})'
        elif op.type==capstone.x86.X86_OP_REG:
            target=f'g[{lift.GPR[md.reg_name(op.reg)][0]}]'
        elif op.type==capstone.x86.X86_OP_MEM:
            if op.mem.base==capstone.x86.X86_REG_RIP:
                address=i.address+i.size+op.mem.disp-BASE
                is_import=address in lift.imports() or im.section_of(address)=='.idata'
                target=f'rd<uint64_t>(G(0x{address:x}))'
                if is_import:target=f'G(0x{address:x})'
            else:
                terms=[]
                if op.mem.base:terms.append(f'g[{lift.GPR[md.reg_name(op.mem.base)][0]}]')
                if op.mem.index:terms.append(f'g[{lift.GPR[md.reg_name(op.mem.index)][0]}]*{op.mem.scale}')
                if op.mem.disp:terms.append(f'({op.mem.disp}ll)')
                target='rd<uint64_t>('+(' + '.join(terms) or '0')+')'
        else:raise ValueError(i.op_str)
        entry='g[4]' if site in tails else '(g[4]-8)'
        push='' if site in tails else f'wr<uint64_t>(g[4]-8,G(0x{site+i.size:x})); '
        stmt=push+f'tse::traffic::CallTrafficService(c,{target},{entry},{str(is_import).lower()});'
        args+=['--site',f'{site:x}={stmt}']
    with Path('engine/src/physics/simulator',out).open('w') as f:subprocess.run(args,stdout=f,check=True)
PY
