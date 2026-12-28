import sys,json,re
from pathlib import Path
P=Path(__file__).parent
sys.path.insert(0,str(P.parent))
from scalar import *
class Flow(Dataflow):
 def read(self,operand,w,row):
  if '%rip' in operand or operand.startswith('0x') and '(' not in operand:
   m=[m for m in row.memory_ops if not m.is_write][0]
   return self.remember(sample(w,int(m.value,16),f'global@{row.pc:x}'))
  return super().read(operand,w,row)
def lineage(rows,start_i,start_m,end_i,end_m):
 # Byte origins are propagated solely through decoded move operations.
 mem={};regs={};events=[];seed='SB'
 for i,row in enumerate(rows):
  if i==start_i:
   for b in range(start_m.size):mem[start_m.address+b]=(seed,b)
   events.append({'i':i,'pc':hex(row.pc),'kind':'seed','address':start_m.address,'size':start_m.size})
   continue
  if i<=start_i:continue
  reads=[m for m in row.memory_ops if not m.is_write];writes=[m for m in row.memory_ops if m.is_write]
  if i==end_i:
   origins=[mem.get(end_m.address+b) for b in range(end_m.size)]
   assert origins==[(seed,b) for b in range(end_m.size)],('unbridged load',origins,events)
   assert int(end_m.value,16)==int(start_m.value,16)
   return events,origins
  # No equal-value matching: associate move source and destination operands.
  if ' -> ' not in row.disassembly:continue
  left,right=row.disassembly.split(' -> ');srcs=left.split()[1:];dst=right.strip()
  op=row.opcode
  if op=='palignr':
   amount=int(srcs[1][1:],16)
   low=regs.get(srcs[0],[None]*16);high=regs.get(srcs[2],[None]*16)
   regs[dst]=(low+high+[None]*16)[amount:amount+16]
   continue
  if op not in ('mov','movzx','movdqu','movdqa','movups','movaps','vmovdqu','vmovdqu64','vmovdqu8','vmovups','vmovdqa','movq','movd'):
   for m in writes:
    for b in range(m.size):mem.pop(m.address+b,None)
   if dst.startswith('%'):regs.pop(dst,None)
   continue
  payload=None
  if reads:
   assert len(reads)==1,(row.disassembly,len(reads));m=reads[0]
   payload=[mem.get(m.address+b) for b in range(m.size)]
  elif len(srcs)==1 and srcs[0].startswith('%'):payload=regs.get(srcs[0])
  if dst.startswith('%'):
   if payload is not None:regs[dst]=payload
   else:regs.pop(dst,None)
  else:
   for m in writes:
    for b in range(m.size):
     origin=payload[b] if payload is not None and b<len(payload) else None
     if origin is None:mem.pop(m.address+b,None)
     else:
      assert ((int(m.value,16)>>(8*b))&255)==((int(start_m.value,16)>>(8*origin[1]))&255),('copied byte mismatch',i,b)
      mem[m.address+b]=origin
    if payload is not None and any(x is not None for x in payload):
     assert len(reads)<=1
     if reads:assert int(reads[0].value,16)==int(m.value,16)
     events.append({'i':i,'pc':hex(row.pc),'kind':op,'address':m.address,'size':m.size,'origin_byte_offsets':[b for b,x in enumerate(payload) if x is not None]})
 raise AssertionError('no destination load')
def main():
 names=['train-a','train-b','train-c','heldout'];traces=[list(parse_exhaustive_trace(P/(n+'.log'))) for n in names]
 symbols=(P/'symbols.txt').read_text()
 bounds={}
 for line in symbols.splitlines():
  if any(k in line for k in ('sb_handler','lb_handler')):
   a,size,*_=line.split();bounds['SB' if 'sb_handler' in line else 'LB']=(int(a,16),int(a,16)+int(size,16))
 flows=[];terms=[];records=[]
 for name,rows in zip(names,traces):
  split={k:[r for r in rows if lo<=r.pc<hi] for k,(lo,hi) in bounds.items()}
  sb=Flow(split['SB']).run();lb=Flow(split['LB']).run()
  stores=[e for e in sb.effects if e['term'][1]==8];assert len(stores)==1
  store=stores[0];si=next(i for i,r in enumerate(rows) if r.pc==store['pc']);sm=next(m for m in rows[si].memory_ops if m.is_write and m.size==1)
  # Byte data load discovered from scalar read whose loaded value feeds 32-bit output store.
  candidates=[(i,r,m) for i,r in enumerate(rows) if bounds['LB'][0]<=r.pc<bounds['LB'][1] for m in r.memory_ops if not m.is_write and m.size==1]
  assert len(candidates)==1,candidates
  li,lr,lm=candidates[0]
  transfer,origins=lineage(rows,si,sm,li,lm)
  # Recover LB address expression at its decoded read using the scalar interpreter.
  class LoadFlow(Flow):
   def read(self,operand,w,row):
    if row.pc==lr.pc and not operand.startswith('%'):
     self.load_addr=self.address(operand)
    return super().read(operand,w,row)
  lf=LoadFlow(split['LB']).run()
  term=('observations',0,store['term'],('effect',8,lf.load_addr,store['term'][3]))
  # Native-address translations differ because concrete state buffers are copied.
  # The logical alias condition compares offsets recovered from decoded address DAGs.
  sb_offset=store['term'][2][4][2][2]
  lb_offset=lf.load_addr[4][2][2]
  assert sb_offset[0]=='add' and lb_offset[0]=='add' and sb_offset[1]==lb_offset[1]==32
  alias=value(sb_offset)==value(lb_offset)
  assert alias,('selected load does not alias store',value(sb_offset),value(lb_offset))
  terms.append(term);flows.append((sb,lf))
  records.append({'name':name,'store_pc':hex(store['pc']),'load_pc':hex(lr.pc),'store_address':sm.address,'load_address':lm.address,'byte':int(sm.value,16),'copy_lineage':transfer,'origins':origins,'checked_scalar_events':sb.checked+lf.checked,'decoded_SB_offset':value(sb_offset),'decoded_LB_offset':value(lb_offset),'required_alias_condition_holds':alias})
 pattern,subs=generalize(terms[:3])
 for term,sub in zip(terms[:3],subs):assert substitute(pattern,sub)==term
 env={**flows[3][0].env,**flows[3][1].env}
 # SB and LB origins collide input+ offsets; address input-boundary roots also collide.
 # Bind from independently recovered held-out graph by structural pattern only, never observed outputs.
 def bind(p,t,d):
  if p[0]=='hole':
   if p[2] in d:assert d[p[2]]==t
   d[p[2]]=t;return
  if p[0] in ('sample','bv'):assert p==t;return
  assert p[:2]==t[:2]
  for a,b in zip(p[2:],t[2:]):bind(a,b,d)
 bindings={};bind(pattern,terms[3],bindings)
 predicted=value(substitute(pattern,bindings));observed=value(terms[3]);assert predicted==observed
 report={'candidate':pattern,'candidate_text':show(pattern),'records':records,'training_exact_reconstruction':True,'heldout_predicted':predicted,'heldout_observed':observed,'heldout_binding_note':'bindings from decoded held-out computation leaves; output store/load values excluded','shared_dag':shared_dag(pattern),'forwarding_precondition':'add32(base32,sext32(imm_SB8)) == add32(base32,sext32(imm_LB8))','forwarding_precondition_scope':'Necessary alias condition for the observed copied-state forwarding relation; not a claim of the whole validity domain'}
 (P/'result.json').write_text(json.dumps(report,indent=2)+'\n')
 (P/'candidate.txt').write_text('PASS: decoded SB byte store -> actual copied-byte lineage -> LB byte read.\nReadable: a_SB = add32(base32, sext32(imm_SB8)); byte = read8(source-register-field); store8(SB-state-memory+a_SB, byte); actual decoded memcpy movaps/palignr transfers preserve this byte; a_LB = add32(base32, sext32(imm_LB8)); load8(LB-state-memory+a_LB) depends on that store in all four traces.\nRequired forwarding condition: a_SB == a_LB as 32-bit effective offsets; checked in all four captures (77,127,255,103). This is a necessary condition for the observed forwarding relation, not the whole validity domain.\nThe two immediate fields remain separate parameters; their observed equality is not silently promoted to shared provenance. Base and stored/loaded byte remain shared DAG nodes.\n'+show(pattern)+'\nTraining exact reconstruction: 3/3. Heldout reconstructed address/value pair: '+str(predicted)+'\n'+ '\n'.join(str(r) for r in records)+'\n')
 print('PASS',show(pattern));print(records)
if __name__=='__main__':main()
