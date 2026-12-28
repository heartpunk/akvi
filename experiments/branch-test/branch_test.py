import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent.parent))
"""Small decoded scalar dataflow experiment, independent of ADDI register/PC choices."""
import json
import re
from pathlib import Path
from parse_exhaustive_trace import parse_exhaustive_trace

ROOT = Path(__file__).parent
CALLER_SAVED = {'rax','rcx','rdx','rsi','rdi','r8','r9','r10','r11'}

def bv(width, value): return ('bv',width,value & ((1<<width)-1))
def sample(width, value, origin): return ('sample',width,origin,value & ((1<<width)-1))
def value(t):
    op,w,*args=t
    if op=='bv': return args[0]
    if op=='sample': return args[1]
    vs=[value(a) for a in args]
    if op=='extract': result=vs[0]>>vs[1]
    elif op=='zext': result=vs[0]
    elif op=='sext': result=vs[0]-(1<<args[0][1]) if vs[0]>>(args[0][1]-1) else vs[0]
    elif op=='add': result=sum(vs)
    elif op=='sub': result=vs[0]-vs[1]
    elif op=='mul': result=vs[0]*vs[1]
    elif op=='or': result=vs[0]|vs[1]
    elif op=='and': result=vs[0]&vs[1]
    elif op=='xor': result=vs[0]^vs[1]
    elif op=='eq': result=int(vs[0]==vs[1])
    elif op=='not': result=1-vs[0]
    elif op=='lshr': result=vs[0]>>(vs[1] & (31 if w==32 else 63))
    elif op=='ashr':
        signed=vs[0]-(1<<w) if vs[0]>>(w-1) else vs[0]
        result=signed>>(vs[1] & (31 if w==32 else 63))
    elif op in ('effect','observations'): return tuple(vs)
    else: raise ValueError(op)
    return result & ((1<<w)-1)

def normal(t):
    if t[0] in ('bv','sample','hole'): return t
    op,w,*args=t;args=[normal(a) for a in args]
    if op=='extract':
        a,offset=args;off=value(offset)
        if off==0 and a[1]==w: return a
        if a[0]=='zext' and off+w<=a[2][1]: return normal(('extract',w,a[2],offset))
        if a[0]=='lshr' and off+w+value(a[3])<=a[1]:
            return normal(('extract',w,a[2],bv(32,off+value(a[3]))))
        if a[0]=='sample': return sample(w,value(a)>>off,f'{a[2]}[{off}:{w}]')
        if a[0]=='bv': return bv(w,value(a)>>off)
    if op=='ashr' and value(args[1])==args[0][1]-8:
        return normal(('sext',w,('extract',8,args[0],bv(32,value(args[1])))))
    if op=='zext' and args[0][1]==w: return args[0]
    return (op,w,*args)

def regspec(token):
    name=token.lstrip('%')
    aliases={'eax':('rax',32),'ebx':('rbx',32),'ecx':('rcx',32),'edx':('rdx',32),
             'esi':('rsi',32),'edi':('rdi',32),'ebp':('rbp',32),'esp':('rsp',32),
             'al':('rax',8),'bl':('rbx',8),'cl':('rcx',8),'dl':('rdx',8)}
    if name in aliases:return aliases[name]
    if re.fullmatch(r'r\d+d',name):return name[:-1],32
    return name,64

class Dataflow:
    def __init__(self, rows):
        self.rows=rows;self.regs={};self.effects=[];self.env={};self.definitions={}
        self.input_base=rows[0].registers['rsi'] # existing binary entry ABI only
        self.pending_invalid=set();self.checked=0;self.comparisons=[]
    def remember(self,t):
        if t[0]=='sample':
            self.env[t[2]]=t
            for off in range(0,t[1],8):
                part=sample(8,value(t)>>off,f'{t[2]}[{off}:8]');self.env[part[2]]=part
        return t
    def define(self,t,pc,deps=()):
        t=normal(t)
        self.definitions.setdefault(t,set()).add(pc)
        for dep in deps:self.definitions[t].update(self.definitions.get(dep,set()))
        if t[0]=='sample':self.remember(t)
        return t
    def readreg(self,token):
        name,w=regspec(token)
        return normal(('extract',w,self.regs[name],bv(32,0)))
    def writereg(self,token,t,pc,deps):
        name,w=regspec(token);assert t[1]==w
        if w==64:self.regs[name]=self.define(t,pc,deps)
        elif w==32:self.regs[name]=self.define(('zext',64,t),pc,deps)
        else:raise ValueError('partial scalar writes outside pilot')
        self.just_written.add(name)
    def address(self,operand):
        m=re.fullmatch(r'(?:0x([0-9a-f]+))?\((%\w+)(?:,(%\w+)(?:,(\d+))?)?\)(?:\[\d+byte\])?',operand)
        assert m,operand
        displacement=int(m[1] or '0',16)
        if displacement>>31:displacement-=1<<32
        parts=[self.readreg(m[2]),bv(64,displacement)]
        if m[3]:parts.append(('mul',64,self.readreg(m[3]),bv(64,int(m[4] or 1))))
        return normal(('add',64,*parts))
    def read(self,operand,w,row):
        if operand.startswith('%'):return self.readreg(operand)
        if operand.startswith('$'):return bv(w,int(operand[1:],16))
        addr=self.address(operand)
        reads=[m for m in row.memory_ops if not m.is_write and m.address==value(addr) and m.size*8==w]
        assert len(reads)==1,(row.disassembly,reads)
        offset=reads[0].address-self.input_base
        origin=f'input+{offset}' if 0<=offset<0x428 else f'memory-read@{row.pc:x}'
        return self.define(self.remember(sample(w,int(reads[0].value,16),origin)),row.pc)
    def run(self):
        previous=None
        for index,row in enumerate(self.rows):
            # Validate modeled writes against the next pre-instruction snapshot.
            if previous is not None:
                for name in self.just_written:
                    assert value(self.regs[name])==row.registers[name],(hex(previous.pc),name,value(self.regs[name]),row.registers[name])
                    self.checked+=1
            for name,actual in row.registers.items():
                if name in ('rip','rflags'):continue
                if name not in self.regs or name in self.pending_invalid or value(self.regs[name])!=actual:
                    self.regs[name]=self.remember(sample(64,actual,f'boundary:{index}:{name}'))
            self.pending_invalid=set();self.just_written=set();previous=row
            op=row.opcode
            if op=='call':self.pending_invalid=CALLER_SAVED.copy();continue
            if op in ('push','pop','ret'):
                self.pending_invalid=set(row.registers)-{'rip','rflags'}
                # Stack bookkeeping is outside the scalar pilot; keep unchanged
                # non-stack registers rather than losing their dataflow.
                self.pending_invalid={'rsp'}
                if op=='pop':self.pending_invalid.update(regspec(x)[0] for x in row.disassembly.split(' -> ')[1].split() if x.startswith('%'))
                continue
            if op=='cmp':
                operands=row.disassembly.split()[1:]
                width=regspec(next(o for o in operands if o.startswith('%')))[1]
                first=self.read(operands[0],width,row);second=self.read(operands[1],width,row)
                nextrow=self.rows[index+1]
                self.comparisons.append({'pc':row.pc,'branch_pc':nextrow.pc,'branch_opcode':nextrow.opcode,
                  'term':('eq',1,first,second),'zf':(nextrow.registers['rflags']>>6)&1,
                  'next_pc':self.rows[index+2].pc if index+2<len(self.rows) else None,
                  'target':int(nextrow.disassembly.split()[-1].lstrip('$'),16) if nextrow.opcode in ('jnz','jz') else None,
                  'slice_pcs':sorted(self.definitions.get(first,set())|self.definitions.get(second,set())|{row.pc,nextrow.pc})})
                assert value(('eq',1,first,second))==((nextrow.registers['rflags']>>6)&1)
                continue
            if op not in ('mov','movzx','lea','shr','sar','or','add','sub','xor'):continue
            left,right=row.disassembly.split(' -> ')
            sources=left.split()[1:];dest=right.strip()
            memsize=re.search(r'\[(\d+)byte\]',dest)
            width=int(memsize[1])*8 if memsize else regspec(dest)[1]
            if op=='lea':
                result=self.address(sources[0]);deps=[self.readreg(x) for x in re.findall(r'%\w+',sources[0])]
            elif op in ('mov','movzx'):
                source_width=(regspec(sources[0])[1] if sources[0].startswith('%') else
                              int(re.search(r'\[(\d+)byte\]',sources[0])[1])*8 if '[' in sources[0] else width)
                first=self.read(sources[0],source_width,row);deps=[first]
                result=first if source_width==width else ('zext',width,first)
            else:
                # DynamoRIO's arithmetic sources precede the destination;
                # sub/shift have immediate first and current destination second.
                first=self.read(sources[0],width,row);second=self.read(sources[1],width,row);deps=[first,second]
                kind={'shr':'lshr','sar':'ashr'}.get(op,op)
                result=(kind,width,second,first) if op in ('sub','shr','sar') else (kind,width,first,second)
            result=self.define(result,row.pc,deps)
            if dest.startswith('%'):self.writereg(dest,result,row.pc,deps)
            else:
                addr=self.address(dest)
                writes=[m for m in row.memory_ops if m.is_write and m.address==value(addr) and m.size*8==width]
                assert len(writes)==1
                assert value(result)==int(writes[0].value,16),(row.disassembly,value(result),writes[0].value)
                self.checked+=1
                effect=('effect',width,addr,result)
                self.effects.append({'pc':row.pc,'term':effect,'value':value(result),'address':value(addr),
                                     'dependency_pcs':sorted(self.definitions.get(result,set()))})
        return self

def generalize(terms):
    substitutions=[{} for _ in terms];pairs={}
    def visit(items):
        if all(item==items[0] for item in items):return items[0]
        if all(item[0]=='sample' and item[1:3]==items[0][1:3] for item in items):
            key=tuple(items)
            if key not in pairs:
                hole=('hole',items[0][1],'V'+str(len(pairs)),items[0][2]);pairs[key]=hole
                for sub,item in zip(substitutions,items):sub[hole[2]]=item
            return pairs[key]
        assert all(item[:2]==items[0][:2] and len(item)==len(items[0]) for item in items),'dependency structures differ'
        return (*items[0][:2],*(visit(tuple(item[i] for item in items)) for i in range(2,len(items[0]))))
    return visit(tuple(terms)),substitutions

def substitute(t,sub):
    if t[0]=='hole':return sub[t[2]]
    if t[0] in ('sample','bv'):return t
    return (*t[:2],*(substitute(x,sub) for x in t[2:]))

def holes(t):
    if t[0]=='hole':return {t[2]:t}
    if t[0] in ('sample','bv'):return {}
    return {k:v for arg in t[2:] for k,v in holes(arg).items()}

def show(t):
    if t[0]=='hole':return f'{t[2]}<{t[3]}>'
    if t[0]=='sample':return f'{value(t)}<{t[2]}>'
    if t[0]=='bv':return str(value(t))
    return f'{t[0]}{t[1]}('+', '.join(show(x) for x in t[2:])+')'

def shared_dag(t):
    intern={};nodes=[]
    def visit(node):
        if node in intern:return intern[node]
        args=list(node[2:]) if node[0] in ('sample','bv','hole') else [visit(x) for x in node[2:]]
        identifier=f'n{len(nodes)}';intern[node]=identifier
        nodes.append({'id':identifier,'op':node[0],'width':node[1],'args':args})
        return identifier
    root=visit(t)
    return {'root':root,'nodes':nodes}


def main():
    names=['train-a','train-b','train-c','heldout']
    traces=[list(parse_exhaustive_trace(ROOT/(name+'.log'))) for name in names]
    assert all(len(r.registers)==18 for rows in traces for r in rows)
    assert all([r.pc for r in rows]==[r.pc for r in traces[0]] for rows in traces[:3])
    flows=[Dataflow(rows).run() for rows in traces]
    maps=[{c['pc']:c for c in flow.comparisons} for flow in flows]
    pcs=[pc for pc,c in maps[0].items() if c['branch_opcode'] in ('jnz','jz') and all(pc in m for m in maps[:3]) and len({m[pc]['term'] for m in maps[:3]})>1]
    assert len(pcs)==1,pcs
    pc=pcs[0];assert pc in maps[3]
    assert maps[0][pc]['branch_opcode']=='jnz'
    terms=[('observations',0,m[pc]['term'],('not',1,m[pc]['term'])) for m in maps[:3]]
    pattern,subs=generalize(terms)
    assert all(substitute(pattern,s)==term for s,term in zip(subs,terms))
    bindings={name:flows[3].env[hole[3]] for name,hole in holes(pattern).items()}
    predicted=value(substitute(pattern,bindings));observed=(maps[3][pc]['zf'],int(maps[3][pc]['next_pc']==maps[3][pc]['target']))
    assert predicted==observed,(predicted,observed)
    for m in maps:
        c=m[pc];assert (1-c['zf'])==int(c['next_pc']==c['target'])
    report={'candidate':pattern,'candidate_text':show(pattern),'shared_candidate_dag':shared_dag(pattern),
      'compare_pc':hex(pc),'branch_pc':hex(maps[0][pc]['branch_pc']),
      'training_same_pc_path':True,'complete_register_snapshots':True,'flag_semantics':'CMP ZF = (sub32(lhs,rhs)==0), normalized to lhs==rhs; JNZ = !ZF','training_exact_reconstructions':3,'heldout_predicted_zf_taken':predicted,'heldout_observed_zf_taken':observed,
      'training_substitutions':subs,'heldout_bindings':bindings,
      'runs':[{'name':name,'instructions':len(rows),'scalar_checks':flow.checked,'comparison':m[pc]} for name,rows,flow,m in zip(names,traces,flows,maps)],
      'scope':'CMP equality zero flag and JNZ branch computation, decoded register/load dependencies; not whole handler recovery'}
    (ROOT/'result.json').write_text(json.dumps(report,indent=2)+'\n')
    lines=['Recovered joint ZF/branch predicate:',show(pattern),'ZF = eq32(input+12,input+8); JNZ taken = not(ZF).',
      f'Three training reconstructions exact; heldout predicted={predicted}; observed={observed}.',
      'Heldout equality flips branch direction; prediction bound only from input reads.']
    for name,rows,m in zip(names,traces,maps):
        c=m[pc];lines.append(f"{name}: zf={c['zf']}; taken={int(c['next_pc']==c['target'])}")
        lines.extend(f'  {r.pc:#x} {r.disassembly}' for r in rows if r.pc in c['slice_pcs'])
    (ROOT/'candidate.txt').write_text('\n'.join(lines)+'\n')
    print('PASS',show(pattern),predicted,observed)
if __name__=='__main__':main()
