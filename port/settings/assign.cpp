#include "msm2/settings.h"
#include "tse/simd.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <limits>
#include <type_traits>

namespace msm2::settings {

namespace {
template<class T> T Read(const void* p) { T v; std::memcpy(&v,p,sizeof v); return v; }
template<class T> void Write(void* p,T v) { std::memcpy(p,&v,sizeof v); }

//314f29e..314f4f5: integer arithmetic truncates at the selected field width.
template<class U,bool Signed>
void Integral(void* target,uint32_t operation,uint64_t value,Reader& reader,Errors& errors) {
    if(operation>4) return;
    const U operand=U(value);
    if(operation==0) { Write(target,operand); return; }
    const U old=Read<U>(target);
    uint64_t result;
    switch(operation) {
        case 1: result=uint64_t(old)+uint64_t(operand); break;
        case 2: result=uint64_t(old)-uint64_t(operand); break;
        case 3: result=uint64_t(old)*uint64_t(operand); break;
        default:
            if(!operand) errors.DivisionFault(reader);
            if constexpr(Signed) {
                using S=std::make_signed_t<U>;
                const int64_t left=std::bit_cast<S>(old),right=std::bit_cast<S>(operand);
                //Byte/word divisions widen to32; only DWORD/QWORD min/-1 faults.
                if constexpr(sizeof(U)>=4)
                    if(left==std::numeric_limits<S>::min() && right==-1) errors.DivisionFault(reader);
                result=uint64_t(left/right);
            } else result=uint64_t(old)/uint64_t(operand);
            break;
    }
    Write(target,U(result));
}

//314f4f6/591 and314f0c6/144 preserve scalar arithmetic's operand order.
void Float(void* target,uint32_t operation,tse::simd::f32x4 operand) {
    if(operation>4) return;
    auto result=operand;
    if(operation) {
        const auto old=tse::simd::load_ss(static_cast<const float*>(target));
        switch(operation) {
            case 1: result=tse::simd::add_ss(operand,old); break;
            case 2: result=tse::simd::sub_ss(old,operand); break;
            case 3: result=tse::simd::mul_ss(operand,old); break;
            case 4: result=tse::simd::div_ss(old,operand); break;
        }
    }
    tse::simd::store_ss(static_cast<float*>(target),result);
}
void Double(void* target,uint32_t operation,tse::simd::f64x2 operand) {
    if(operation>4) return;
    auto result=operand;
    if(operation) {
        const auto old=tse::simd::load_sd(static_cast<const double*>(target));
        switch(operation) {
            case 1: result=tse::simd::add_sd(operand,old); break;
            case 2: result=tse::simd::sub_sd(old,operand); break;
            case 3: result=tse::simd::mul_sd(operand,old); break;
            case 4: result=tse::simd::div_sd(old,operand); break;
        }
    }
    tse::simd::store_sd(static_cast<double*>(target),result);
}
//314ee0a: unsigned64 converts with a conditional2^63 subtraction and high-bit add.
uint64_t Unsigned64(tse::simd::f64x2 value) {
    const auto boundary=tse::simd::set_sd(0x1p63);
    uint64_t high=0;
    if(!tse::simd::comi_sd(value,boundary).cf) {
        value=tse::simd::sub_sd(value,boundary);
        if(tse::simd::comi_sd(value,boundary).cf) high=uint64_t(1)<<63;
    }
    return uint64_t(tse::simd::cvttsd_si64(value))+high;
}
}

int32_t FindSelectValue(const void* metadata,uint32_t hash) {
    const auto* type=static_cast<const uint8_t*>(metadata);
    const int32_t count=Read<int32_t>(type+0xc);
    const auto* hashes=Read<const uint8_t*>(type+0x20);
    for(int64_t index=0;index<count;++index)
        if(Read<uint32_t>(hashes+index*4)==hash)return int32_t(index);
    return -1;
}
bool FindBitMask(const void* metadata,uint32_t hash,uint32_t* out) {
    const auto* type=static_cast<const uint8_t*>(metadata);
    const uint32_t count=Read<uint32_t>(type);
    if(count) {
        const auto* hashes=Read<const uint8_t*>(type+0x28);
        for(uint32_t index=0;index<count;++index)if(Read<uint32_t>(hashes+uint64_t(index)*4)==hash) {
            const auto* values=Read<const uint8_t*>(type+0x18);
            const uint32_t value=Read<uint32_t>(values+uint64_t(index)*4);
            Write(out,value);return true;
        }
    }
    return false;
}
void AssignName(Reader& reader,uint32_t operation,const char* name,uint32_t length,NameAssignmentEnv& env) {
    const int32_t depth=Read<int32_t>(reader.b+0x144);
    if(depth<2)env.Fatal(reader,"Can't apply a setting without an object");
    const auto* selected=reader.b+int64_t(depth)*32+0x128;
    if(!Read<void*>(selected+0x10))return;
    if(selected[1]>=3)env.Fatal(reader,"Unknown or unsupported assignment");
    if(selected[0]==11) {
        if(operation)env.Fatal(reader,"Only vanilla assignment makes sense for selects");
        const uint32_t hash=NameHash(name,length);
        const int32_t index=FindSelectValue(Read<const void*>(selected+0x18),hash);
        if(index==-1 && hash!=0xb055de01u)env.FatalName(reader,"No such select value: \"%.*s\"",length,name);
        Write<int32_t>(Read<void*>(selected+0x10),index);
        return;
    }
    if(selected[0]!=12)env.Fatal(reader,"Unsupported field type");
    uint32_t accumulated=0,iteration=0;
    auto* current=reader.b+0x118;
    for(;;) {
        const int32_t prior=std::bit_cast<int32_t>(iteration++);
        if(prior>0) {
            if(Read<uint32_t>(current)!=0)env.ExpectedToken(reader,0);
            Token value;std::memcpy(value.b,current,32);
            NextToken(reader,current);
            name=Read<const char*>(value.b+0x10);length=Read<uint32_t>(value.b+0x18);
        }
        uint32_t mask;
        if(!FindBitMask(Read<const void*>(selected+0x18),NameHash(name,length),&mask))
            env.FatalName(reader,"No such bit in bit field: \"%.*s\"",length,name);
        accumulated|=mask;
        if(Read<uint32_t>(current)!=19)break;
        NextToken(reader,current);
    }
    void* target=Read<void*>(selected+0x10);
    switch(operation) {
        case 0:Write(target,accumulated);break;
        case 1:Write(target,Read<uint32_t>(target)|accumulated);break;
        case 2:Write(target,Read<uint32_t>(target)&~accumulated);break;
        default:env.Fatal(reader,"Assignment type does not make sense for bitfields");
    }
}
void AssignmentEnv::SelectName(Reader& reader,uint32_t operation,const char* name,uint32_t length) {
    AssignName(reader,operation,name,length,*this);
}
char* CopyString(char* destination,const char* source,uint64_t bytes,bool raw) {
    if(raw) {
        std::memcpy(destination,source,size_t(bytes-1));
        destination[bytes-1]=0;
        return destination;
    }
    if(!destination || !source || !bytes)return destination;
    char* out=destination;
    uint8_t previous=0;
    while(bytes>1) {
        uint8_t c=uint8_t(*source++);
        const uint64_t prior=bytes--;
        if(c=='\\' && previous!='\\') {previous=c;bytes=prior;continue;}
        if(previous=='\\') {
            if(c=='n')c='\n';
            else if(c=='r')c='\r';
            else if(c=='t')c='\t';
            else if(c!='"' && c!='\\') {*out++=char(previous);--bytes;}
            previous=0;
        }
        *out++=char(c);
    }
    *out=0;
    return destination;
}
void AssignString(Reader& reader,uint32_t operation,const Token& input,StringAssignmentEnv& env) {
    const int32_t depth=Read<int32_t>(reader.b+0x144);
    if(depth<2)env.Fatal(reader,"Can't apply a setting without an object");
    const auto* selected=reader.b+int64_t(depth)*32+0x128;
    if(!Read<void*>(selected+0x10))return;
    if(selected[1]>=3)env.Fatal(reader,"Unknown or unsupported assignment");
    if(operation)env.Fatal(reader,"Only basic assignment makes sense for strings");
    const uint8_t type=selected[0];
    if(type>20 || !(0x110400u&(1u<<type)))env.Fatal(reader,"Attempt to assign string to non-string");
    int32_t level=depth-1;
    const uint8_t* parent=nullptr;
    for(;level>=1;--level) {
        parent=reader.b+int64_t(level)*32+0x128;
        if(parent[0]==13)break;
    }
    if(level<1)env.Fatal(reader,"Could not find a parent struct");
    void* context=env.StructContext(Read<void*>(parent+0x10),Read<void*>(parent+0x18));
    const Token* value=nullptr;
    Token argument;
    const uint32_t kind=Read<uint32_t>(input.b);
    if(kind==5)value=&input;
    else if(kind==6 || kind==7) {
        const int32_t index=Read<int32_t>(input.b+0x10),count=Read<int32_t>(reader.b+0xd68);
        if(index>count)env.StringArgumentError(reader,index,count);
        Write<int32_t>(reader.b+0xd78,std::max(index,Read<int32_t>(reader.b+0xd78)));
        const char* text=Read<const char*>(Read<const uint8_t*>(reader.b+0xd70)+int64_t(index)*8-8);
        Reader source;
        Write(source.b,text);Write(source.b+8,text+std::strlen(text));Write<uint32_t>(source.b+0x10,1);
        const size_t filenameBytes=std::min<size_t>(std::strlen(reinterpret_cast<const char*>(reader.b+0x14)),255);
        std::memcpy(source.b+0x14,reader.b+0x14,filenameBytes);source.b[0x14+filenameBytes]=0;
        ReadString(source,argument.b,kind==7?2:0);
        argument.b[0x20]=kind==7;
        value=&argument;
    }
    //315133b intentionally assumes one of the three supported token kinds.
    if(selected[0]==10) {
        void* field=Read<void*>(selected+0x10);
        const uint32_t hash=TokenHash(*value);
        env.StringField(field,Read<const char*>(value->b+0x10),Read<uint32_t>(value->b+0x18),hash,context,value->b[0x20]!=0);
    } else {
        const uint64_t extent=Read<uint64_t>(value->b+0x18)+1;
        const uint32_t bytes=std::bit_cast<int64_t>(extent)>512?512:uint32_t(extent);
        std::array<char,512> text;
        CopyString(text.data(),Read<const char*>(value->b+0x10),bytes,value->b[0x20]!=0);
        const uint64_t hash=env.AssetHash(text.data());
        void* field=Read<void*>(selected+0x10);
        if(selected[0]==16)env.AssetField(field,text.data(),bytes,hash,context);
        else Write(field,hash);
    }
}
void AssignmentEnv::String(Reader& reader,uint32_t operation,const Token& value) {
    AssignString(reader,operation,value,*this);
}
void SetArrayElement(void* array,int32_t index,const Token& token,uint8_t type,void* context,
                     StringAssignmentEnv& env) {
    const uint32_t kind=Read<uint32_t>(token.b);
    auto* data=static_cast<uint8_t*>(array);
    const int64_t offset=index;
    if(kind==8 && type<=9) {
        const uint64_t value=Read<uint64_t>(token.b+0x10);
        switch(type) {
            case 0:case 4:Write<uint8_t>(data+offset,uint8_t(value));break;
            case 1:case 5:Write<uint16_t>(data+offset*2,uint16_t(value));break;
            case 2:case 6:Write<uint32_t>(data+offset*4,uint32_t(value));break;
            case 3:case 7:Write(data+offset*8,value);break;
            case 8:tse::simd::store_ss(reinterpret_cast<float*>(data+offset*4),
                       tse::simd::cvtsi64_ss(tse::simd::setzero_ps(),std::bit_cast<int64_t>(value)));break;
            case 9:tse::simd::store_sd(reinterpret_cast<double*>(data+offset*8),
                       tse::simd::cvtsi64_sd(tse::simd::setzero_pd(),std::bit_cast<int64_t>(value)));break;
        }
    } else if(kind==5 && type==10) {
        void* field=data+offset*16;
        const uint32_t hash=TokenHash(token);
        env.StringField(field,Read<const char*>(token.b+0x10),Read<uint32_t>(token.b+0x18),
                        hash,context,token.b[0x20]!=0);
    } else if(kind==10 && type==15) {
        Write(data+offset,Read<uint8_t>(token.b+0x10));
    } else if(kind==9 && type<=9) {
        const auto value=tse::simd::load_sd(reinterpret_cast<const double*>(token.b+0x10));
        switch(type) {
            case 0:case 4:Write<uint8_t>(data+offset,uint8_t(tse::simd::cvttsd_si32(value)));break;
            case 1:case 5:Write<uint16_t>(data+offset*2,uint16_t(tse::simd::cvttsd_si32(value)));break;
            case 2:Write<uint32_t>(data+offset*4,uint32_t(tse::simd::cvttsd_si64(value)));break;
            case 3:Write(data+offset*8,Unsigned64(value));break;
            case 6:Write<uint32_t>(data+offset*4,uint32_t(tse::simd::cvttsd_si32(value)));break;
            case 7:Write<uint64_t>(data+offset*8,uint64_t(tse::simd::cvttsd_si64(value)));break;
            case 8:tse::simd::store_ss(reinterpret_cast<float*>(data+offset*4),
                       tse::simd::cvtsd_ss(tse::simd::setzero_ps(),value));break;
            case 9:tse::simd::store_sd(reinterpret_cast<double*>(data+offset*8),value);break;
        }
    }
}
void AssignArray(Reader& reader,uint32_t operation,ArrayEnv& env) {
    const int32_t depth=Read<int32_t>(reader.b+0x144);
    if(depth<2)env.Fatal(reader,"Can't apply a setting without an object");
    auto* selected=reader.b+int64_t(depth)*32+0x128;
    //3150558/599: the assignment router excludes absent arrays; unsupported present modes fail first.
    if(Read<void*>(selected+0x10) && selected[1]>=3)env.Fatal(reader,"Unknown or unsupported assignment");
    if(!Read<void*>(selected+0x10))selected=nullptr;
    const auto* parent=reader.b+int64_t(depth-1)*32+0x128;
    void* context=env.StructContext(Read<void*>(parent+0x10),Read<void*>(parent+0x18));
    if(selected[1]==1 && operation)env.Fatal(reader,"Only direct assignment is supported for fixed arrays");
    if(selected[1]==2 && operation>1)env.Fatal(reader,"Only = and += (append) are supported for dynamic arrays");
    if(selected[0]>15 || (selected[0]>=11 && selected[0]<=14))env.Fatal(reader,"Unsupported array element type");
    uint8_t* array=nullptr;
    int32_t index=0;
    if(selected[1]==2) {
        array=Read<uint8_t*>(selected+0x10);
        if(!operation)env.ResetArray(selected[0],Read<void*>(array),reinterpret_cast<uint32_t*>(array+8),selected[0]==10?context:nullptr);
    } else if(selected[1]==1) {
        void* storage=Read<void*>(selected+0x10);
        const uint32_t count=Read<uint32_t>(selected+4);
        const uint8_t type=selected[0];
        if(type==10)env.ClearStrings(storage,count,context);
        else {
            constexpr uint8_t strides[]{1,2,4,8,1,2,4,8,4,8};
            std::memset(storage,0,uint64_t(count)*(type==15?1:strides[type]));
        }
    }
    auto* current=reader.b+0x118;
    for(;;) {
        if(Read<uint32_t>(current)==16) {
            NextToken(reader,current);
            if(selected[1]==1 && index>Read<int32_t>(selected+4))
                env.ArrayWarning(reader,"Cannot store %d elements in a fixed array of size %d. The excess element(s) have been ignored.",
                                 uint32_t(index),Read<uint32_t>(selected+4));
            return;
        }
        bool substituted=false;
        InputState saved;
        if(Read<uint32_t>(current)==17) {
            Token argument;std::memcpy(argument.b,current,sizeof argument.b);
            NextToken(reader,current);
            const int32_t argumentIndex=Read<int32_t>(argument.b+0x10),count=Read<int32_t>(reader.b+0xd68);
            if(argumentIndex>count)env.ArrayArgumentError(reader,argumentIndex,Read<const char*>(reader.b+0xd80),count);
            Write<int32_t>(reader.b+0xd78,std::max(argumentIndex,Read<int32_t>(reader.b+0xd78)));
            const char* text=Read<const char*>(Read<const uint8_t*>(reader.b+0xd70)+int64_t(argumentIndex)*8-8);
            SubstituteInput(reader,saved,text,int32_t(std::strlen(text)));substituted=true;
        }
        Token value;const uint32_t kind=Read<uint32_t>(current);
        if(kind==8) {
            std::memcpy(value.b,current,sizeof value.b);NextToken(reader,current);ReadUnit(reader,value.b);
            const uint64_t number=Read<uint64_t>(value.b+0x10);
            const uint8_t type=selected[0];uint64_t converted=number;
            switch(type) {
                case 0:converted=uint8_t(number);break;
                case 1:converted=uint16_t(number);break;
                case 2:converted=uint32_t(number);break;
                case 3:case 7:break;
                case 4:converted=uint64_t(int64_t(std::bit_cast<int8_t>(uint8_t(number))));break;
                case 5:converted=uint64_t(int64_t(std::bit_cast<int16_t>(uint16_t(number))));break;
                case 6:converted=uint64_t(int64_t(std::bit_cast<int32_t>(uint32_t(number))));break;
                case 8:converted=uint64_t(tse::simd::cvttss_si64(tse::simd::cvtsi64_ss(tse::simd::setzero_ps(),std::bit_cast<int64_t>(number))));break;
                case 9:converted=uint64_t(tse::simd::cvttsd_si64(tse::simd::cvtsi64_sd(tse::simd::setzero_pd(),std::bit_cast<int64_t>(number))));break;
                default:converted=~number;break;
            }
            if(number!=converted) {
                if(type==8)env.ArrayWarning(reader,"Insufficient precision available to store integral value %lli in f32 field. %lli will be stored.",number,converted);
                else if(type==9)env.ArrayWarning(reader,"Insufficient precision available to store integral value %lli in f64 field. %lli will be stored.",number,converted);
                else env.ArrayRangeError(reader,number,type);
            }
        } else {
            if(kind!=5 && kind!=9 && kind!=10)env.ArrayLiteralError(reader,kind);
            std::memcpy(value.b,current,sizeof value.b);NextToken(reader,current);
        }
        if(selected[1]==2) {
            const uint8_t type=selected[0];
            const uint32_t appended=(type<=10 || type==15 || type==17 || type==18 || type==20)?
                env.AppendArray(type,array,reinterpret_cast<uint32_t*>(array+8),reinterpret_cast<uint32_t*>(array+12),context):UINT32_MAX;
            index=std::bit_cast<int32_t>(appended);
            SetArrayElement(Read<void*>(array),index,value,selected[0],context,env);
        } else if(selected[1]==1) {
            if(index<Read<int32_t>(selected+4))SetArrayElement(Read<void*>(selected+0x10),index,value,selected[0],context,env);
            index=std::bit_cast<int32_t>(uint32_t(index)+1);
        }
        if(substituted)std::memcpy(reader.b,saved.b,sizeof saved.b);
        if(Read<uint32_t>(current)==21)NextToken(reader,current);
    }
}
void ClearString(void* field,void* heap,MapEnv& env) {
    void* allocation=Read<void*>(field);
    if(allocation && !(uint64_t(uintptr_t(allocation))>>63))env.Free(heap,allocation);
    Write<void*>(field,nullptr);
}
void ClearScalarString(void* field,void* heap,MapEnv& env) {
    ClearString(field,heap,env);
    Write<uint64_t>(field,0);Write<uint64_t>(static_cast<uint8_t*>(field)+8,0);
}
void SetString(void* field,const char* text,uint32_t length,uint32_t hash,void* heap,bool raw,MapEnv& env) {
    ClearString(field,heap,env);
    const uint32_t bytes=length+1;
    void* allocation=env.Allocate(heap,uint64_t(int64_t(std::bit_cast<int32_t>(bytes))),"Scalar String Set Length Hash",1);
    Write(field,allocation);Write(static_cast<uint8_t*>(field)+8,length);Write(static_cast<uint8_t*>(field)+12,hash);
    if(!length)Write<uint8_t>(allocation,0);
    else CopyString(static_cast<char*>(allocation),text,bytes,raw);
}

void ParseAssignment(Reader& reader,AssignmentEnv& env) {
    auto* current=reader.b+0x118;
    Token operation;
    std::memcpy(operation.b,current,sizeof operation.b);
    const bool skipped=reader.b[0x140] || Read<uint32_t>(reader.b+0xd48);
    const int32_t depth=Read<int32_t>(reader.b+0x144);
    if(depth<2)env.Fatal(reader,"Can't apply a setting without an object");
    auto* selected=reader.b+int64_t(depth)*32+0x128;
    if(!Read<void*>(selected+0x10))selected=nullptr;
    const uint32_t op=Read<uint32_t>(operation.b+0x10);
    if(selected) {
        const uint8_t group=selected[1];
        if((group&0xfd)!=0 && group!=1)env.Fatal(reader,"Unknown or unsupported assignment");
        if(group==0 && (selected[0]==10 || selected[0]==16)) {
            if(Read<uint32_t>(current)!=2)env.Fatal(reader,"Did not find assignment operator following string setting");
            if(Read<uint32_t>(reader.b+0x128))env.Fatal(reader,"Only basic assignment makes sense for strings");
            const uint32_t mode=reader.b[0xd88]&1;
            if(mode)RestartStringInput(reader);
            Token value;
            if(!ReadString(reader,value.b,mode)) {
                const uint32_t kind=Read<uint32_t>(value.b);
                if(kind==24)env.Fatal(reader,"Ran out of input data before finding the end of a string");
                if(kind==23)env.Fatal(reader,"An error occurred while parsing a string, likely a problem with the strings delimiters");
                env.Fatal(reader,"An unhandled error occurred while parsing a string.");
            }
            NextToken(reader,current);
            if(!skipped)env.String(reader,0,value);
            return;
        }
    }
    if(Read<uint32_t>(current)!=2)env.ExpectedToken(reader,2);
    NextToken(reader,current);
    bool substituted=false;
    InputState saved;
    //3152735/282a allow one token17 and then one token7 substitution, preserving the last saved input.
    for(uint32_t kind:{17u,7u})if(Read<uint32_t>(current)==kind) {
        Token argument;
        std::memcpy(argument.b,current,sizeof argument.b);
        NextToken(reader,current);
        if(skipped)return;
        const int32_t index=Read<int32_t>(argument.b+0x10);
        const int32_t count=Read<int32_t>(reader.b+0xd68);
        if(index>count)env.ArgumentError(reader,index,Read<const char*>(reader.b+0xd80),count);
        Write<int32_t>(reader.b+0xd78,std::max(index,Read<int32_t>(reader.b+0xd78)));
        const char* text=Read<const char*>(Read<const uint8_t*>(reader.b+0xd70)+int64_t(index)*8-8);
        SubstituteInput(reader,saved,text,int32_t(std::strlen(text)));
        substituted=true;
    }
    const uint32_t kind=Read<uint32_t>(current);
    switch(kind) {
        case 8: {
            Token value;std::memcpy(value.b,current,sizeof value.b);
            NextToken(reader,current);ReadUnit(reader,value.b);
            if(!skipped)AssignInteger(reader,op,Read<uint64_t>(value.b+0x10),env);
            break;
        }
        case 9: {
            Token value;std::memcpy(value.b,current,32);
            NextToken(reader,current);
            if(!skipped)AssignDouble(reader,op,Read<double>(value.b+0x10),env);
            break;
        }
        case 5: {
            Token value;std::memcpy(value.b,current,sizeof value.b);
            NextToken(reader,current);
            if(!skipped)env.String(reader,op,value);
            break;
        }
        case 10: {
            Token value;std::memcpy(value.b,current,32);
            NextToken(reader,current);
            if(!skipped) {
                const int32_t level=Read<int32_t>(reader.b+0x144);
                if(level<2)env.Fatal(reader,"Can't apply a setting without an object");
                const auto* selection=reader.b+int64_t(level)*32+0x128;
                void* target=Read<void*>(selection+0x10);
                if(target) {
                    if(selection[1]>=3)env.Fatal(reader,"Unknown or unsupported assignment");
                    if(op)env.Fatal(reader,"Only basic assignment makes sense for booleans");
                    if(selection[0]!=15)env.Fatal(reader,"unsupported type");
                    Write<uint8_t>(target,value.b[0x10]!=0);
                }
            }
            break;
        }
        case 0: {
            Token value;std::memcpy(value.b,current,32);
            NextToken(reader,current);
            if(!skipped && selected)env.SelectName(reader,op,Read<const char*>(value.b+0x10),Read<uint32_t>(value.b+0x18));
            else while(Read<uint32_t>(current)==19) {
                NextToken(reader,current);
                if(Read<uint32_t>(current)!=0)env.ExpectedToken(reader,0);
                NextToken(reader,current);
            }
            break;
        }
        case 15:
            NextToken(reader,current);
            if(!skipped && selected)env.Array(reader,op);
            else {
                for(;;) {
                    const uint32_t item=Read<uint32_t>(current);
                    if(item==16) {NextToken(reader,current);break;}
                    if(item==8) {NextToken(reader,current);ReadUnit(reader,nullptr);}
                    else {
                        if(item>17 || !(0x206e0u&(1u<<item)))env.UnexpectedArrayToken(reader,item);
                        NextToken(reader,current);
                    }
                    if(Read<uint32_t>(current)==21)NextToken(reader,current);
                }
            }
            break;
        default:env.Fatal(reader,"unsupported literal value");
    }
    if(substituted) {
        std::memcpy(reader.b,saved.b,0x118);
        std::memcpy(current,saved.b+0x118,0x28);
    }
}

SceneSettings* ConstructSceneSettings(SceneSettings& scene) {
    std::memset(scene.b,0,sizeof scene.b);
    return &scene;
}

bool ResetSceneSettings(SceneSettings& scene) {
    Write<uint32_t>(scene.b+0x64,0x3ccccccd);
    Write<uint32_t>(scene.b+0x60,0x3e000000);
    constexpr uint32_t defaults[]={
        0x18000,0x800,0x5800,0x5800,0x24000,0x28000,0x1000,0x1000,
        0x1000,0x400,0x800,0x1000,0x1000,0x1000,0x80,0x20,
        0x4000,0x4000,0x40000,0x4000,0x800,0x800,0x200,0x100
    };
    for(size_t i=0;i<std::size(defaults);++i) Write<uint32_t>(scene.b+i*4,defaults[i]);
    Write<uint32_t>(scene.b+0x68,0xff);
    scene.b[0x6c]=0;
    return true;
}

void AssignInteger(Reader& reader,uint32_t operation,uint64_t value,Errors& errors) {
    const int32_t count=Read<int32_t>(reader.b+0x144);
    if(count<2) errors.Fatal(reader,"Can't apply a setting without an object");
    const auto* selector=reader.b+int64_t(count)*32+0x128;
    void* target=Read<void*>(selector+0x10);
    if(!target) return;
    if(selector[1]>=3) errors.Fatal(reader,"Unknown or unsupported assignment");
    switch(selector[0]) {
        case 0: Integral<uint8_t,false>(target,operation,value,reader,errors); break;
        case 1: Integral<uint16_t,false>(target,operation,value,reader,errors); break;
        case 2: Integral<uint32_t,false>(target,operation,value,reader,errors); break;
        case 3: Integral<uint64_t,false>(target,operation,value,reader,errors); break;
        case 4: Integral<uint8_t,true>(target,operation,value,reader,errors); break;
        case 5: Integral<uint16_t,true>(target,operation,value,reader,errors); break;
        case 6: Integral<uint32_t,true>(target,operation,value,reader,errors); break;
        case 7: Integral<uint64_t,true>(target,operation,value,reader,errors); break;
        case 8:
            if(operation<=4) Float(target,operation,tse::simd::cvtsi64_ss(tse::simd::setzero_ps(),std::bit_cast<int64_t>(value)));
            break;
        case 9:
            if(operation<=4) Double(target,operation,tse::simd::cvtsi64_sd(tse::simd::setzero_pd(),std::bit_cast<int64_t>(value)));
            break;
        case 12:
            if(value) errors.Fatal(reader,"Non-zero values may not be assigned to bitfield settings");
            Write<uint32_t>(target,0);
            break;
        default: errors.Fatal(reader,"unsupported type");
    }
}

void AssignDouble(Reader& reader,uint32_t operation,double value,Errors& errors) {
    const int32_t count=Read<int32_t>(reader.b+0x144);
    if(count<2) errors.Fatal(reader,"Can't apply a setting without an object");
    const auto* selector=reader.b+int64_t(count)*32+0x128;
    void* target=Read<void*>(selector+0x10);
    if(!target) return;
    if(selector[1]>=3) errors.Fatal(reader,"Unknown or unsupported assignment");
    const auto operand=tse::simd::set_sd(value);
    switch(selector[0]) {
        case 0:
            if(operation<=4) Integral<uint8_t,false>(target,operation,uint64_t(tse::simd::cvttsd_si32(operand)),reader,errors);
            break;
        case 1:
            if(operation<=4) Integral<uint16_t,false>(target,operation,uint64_t(tse::simd::cvttsd_si32(operand)),reader,errors);
            break;
        case 2:
            if(operation<=4) Integral<uint32_t,false>(target,operation,uint64_t(tse::simd::cvttsd_si64(operand)),reader,errors);
            break;
        case 3:
            if(operation<=4) Integral<uint64_t,false>(target,operation,Unsigned64(operand),reader,errors);
            break;
        case 4:
            if(operation<=4) Integral<uint8_t,true>(target,operation,uint64_t(tse::simd::cvttsd_si32(operand)),reader,errors);
            break;
        case 5:
            if(operation<=4) Integral<uint16_t,true>(target,operation,uint64_t(tse::simd::cvttsd_si32(operand)),reader,errors);
            break;
        case 6:
            if(operation<=4) Integral<uint32_t,true>(target,operation,uint64_t(tse::simd::cvttsd_si32(operand)),reader,errors);
            break;
        case 7:
            if(operation<=4) Integral<uint64_t,true>(target,operation,uint64_t(tse::simd::cvttsd_si64(operand)),reader,errors);
            break;
        case 8:
            if(operation<=4) Float(target,operation,tse::simd::cvtsd_ss(tse::simd::setzero_ps(),operand));
            break;
        case 9: Double(target,operation,operand); break;
        case 12:
            //314f1b2 testsZF only; unordered NaN, as well as +/-zero, writes zero.
            if(!tse::simd::comi_sd(operand,tse::simd::setzero_pd()).zf)
                errors.Fatal(reader,"Non-zero values may not be assigned to bitfield settings");
            Write<uint32_t>(target,0);
            break;
        default: errors.Fatal(reader,"unsupported type");
    }
}
}  //namespace msm2::settings
