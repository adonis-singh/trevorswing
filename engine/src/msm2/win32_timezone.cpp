// Time zone of the MSM2 program platform as Wine's: ntdll's get_timezone_info (the host's current-year rules from
// localtime, matched against the registry's Windows time zones; dlls/ntdll/unix/system.c), kernelbase's
// GetDynamicTimeZoneInformation (the names from tzres.dll through RegLoadMUIStringW) and get_timezone_id
// (dlls/kernelbase/locale.c, registry.c). The Time Zones keys come from the user's prefix (msm2-machine.reg).
#include "win32.h"
#include "win32_resources.h"
#include <cstddef>
#include <cstring>
#include <map>
#include <ctime>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace tse {
namespace {
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
constexpr uint64_t HKLM=0x80000002;

struct SystemTime {uint16_t year,month,dayOfWeek,day,hour,minute,second,milliseconds;};
// RTL_DYNAMIC_TIME_ZONE_INFORMATION
struct Tzi {
    int32_t bias;
    char16_t standardName[32];
    SystemTime standardDate;
    int32_t standardBias;
    char16_t daylightName[32];
    SystemTime daylightDate;
    int32_t daylightBias;
    char16_t keyName[128];
    uint8_t dynamicDaylightTimeDisabled;
};
static_assert(sizeof(Tzi)==432&&offsetof(Tzi,keyName)==172);

int WeekdayToMday(int year,int day,int mon,int dayOfWeek) {
    tm date{};
    date.tm_year=year;date.tm_mon=mon;date.tm_mday=-1;date.tm_wday=-1;
    time_t tmp;
    do {date.tm_mday++;tmp=mktime(&date);} while(date.tm_wday!=dayOfWeek||date.tm_mon!=mon);
    int mday=date.tm_mday;
    for(int wday=1;wday<day;++wday) {
        date.tm_mday+=7;tmp=mktime(&date);
        tm* t=localtime(&tmp);
        if(t->tm_mon!=mon)break;
        mday=t->tm_mday;
    }
    return mday;
}
bool MatchDate(const SystemTime& st,const SystemTime& reg) {
    if(st.month!=reg.month)return false;
    if(!st.month)return true;
    uint16_t day=reg.day;
    if(!reg.year)day=uint16_t(WeekdayToMday(st.year-1900,reg.day,reg.month-1,reg.dayOfWeek));
    if(!reg.year&&reg.hour==23&&reg.minute==59&&reg.second==59&&reg.milliseconds==999)
        return st.day==day+1&&!st.hour&&!st.minute&&!st.second&&!st.milliseconds;
    return st.day==day&&st.hour==reg.hour&&st.minute==reg.minute&&st.second==reg.second&&st.milliseconds==reg.milliseconds;
}
bool MatchPastBias(time_t past,int32_t pastBias) {
    if(!past)return true;
    tm* t=gmtime(&past);
    return int32_t((mktime(t)-past)/60)==pastBias;
}
bool MatchName(const std::string& tzName,const Tzi& reg) {
    struct M {const char16_t* key;const char* shortName;time_t past;int32_t pastBias;};
    static const M mapping[]={{u"North Korea Standard Time","KST",1451606400,-510},{u"Korea Standard Time","KST",1451606400,-540},
                              {u"Tokyo Standard Time","JST",0,0},{u"Yakutsk Standard Time","+09",0,0}};
    if(reg.daylightDate.month)return true;
    for(const M& m:mapping)
        if(std::u16string(m.key)==reg.keyName)return tzName==m.shortName&&MatchPastBias(m.past,m.pastBias);
    return true;
}
// reg_query_value: the value of exactly that type, at most `count` bytes
bool RegValue(Win32Call& c,const std::u16string& key,const std::u16string& name,uint32_t type,void* out,size_t count) {
    uint32_t t=0;std::vector<uint8_t> data;
    if(!Win32RegQuery(c,HKLM,key,name,t,data)||t!=type||data.size()>count)return false;
    std::memcpy(out,data.data(),data.size());
    return true;
}
void FindRegTzInfo(Win32Call& c,Tzi& tzi,const std::string& tzName,int year) {
    const std::u16string root=u"Software\\Microsoft\\Windows NT\\CurrentVersion\\Time Zones";
    const std::string y=std::to_string(year);
    const std::u16string yearW(y.begin(),y.end());
    for(const std::u16string& name:Win32RegEnumKeys(c,HKLM,root)) {
        const std::u16string key=root+u"\\"+name;
        Tzi reg{};
        std::memcpy(reg.keyName,name.data(),std::min<size_t>(name.size(),127)*2);
        if(!RegValue(c,key,u"MUI_Std",1,reg.standardName,sizeof reg.standardName)&&
           !RegValue(c,key,u"Std",1,reg.standardName,sizeof reg.standardName))continue;
        if(!RegValue(c,key,u"MUI_Dlt",1,reg.daylightName,sizeof reg.daylightName)&&
           !RegValue(c,key,u"Dlt",1,reg.daylightName,sizeof reg.daylightName))continue;
        struct {int32_t bias,stdBias,dltBias;SystemTime stdDate,dltDate;} data;
        static_assert(sizeof(data)==44);
        if(!RegValue(c,key+u"\\Dynamic DST",yearW,3,&data,sizeof data)&&!RegValue(c,key,u"TZI",3,&data,sizeof data))continue;
        reg.bias=data.bias;reg.standardBias=data.stdBias;reg.daylightBias=data.dltBias;
        reg.standardDate=data.stdDate;reg.daylightDate=data.dltDate;
        if(tzi.bias==reg.bias&&MatchDate(tzi.standardDate,reg.standardDate)&&MatchDate(tzi.daylightDate,reg.daylightDate)&&
           MatchName(tzName,reg)) {tzi=reg;return;}
    }
    Stop("no registry time zone matches the host's");
}
time_t FindDstChange(time_t start,time_t end,int& isDst) {
    uint64_t lo=uint64_t(start),hi=uint64_t(end);
    tm* t=localtime(&start);
    isDst=!t->tm_isdst;
    while(lo<=hi) {
        const time_t pos=time_t((lo+hi)/2);
        t=localtime(&pos);
        if(t->tm_isdst!=isDst)lo=uint64_t(pos)+1;else hi=uint64_t(pos)-1;
    }
    return time_t(lo);
}
SystemTime FromTm(const tm* t) {
    return {uint16_t(t->tm_year+1900),uint16_t(t->tm_mon+1),uint16_t(t->tm_wday),uint16_t(t->tm_mday),uint16_t(t->tm_hour),
            uint16_t(t->tm_min),uint16_t(t->tm_sec),0};
}
// ntdll get_timezone_info (cached per year and bias)
Tzi TimezoneInfo(Win32Call& c) {
    static std::mutex mutex;static Tzi cached;static int currentYear=-1,currentBias=65535;
    std::lock_guard<std::mutex> lock(mutex);
    time_t yearStart=time(nullptr);
    tm* t=gmtime(&yearStart);
    const int bias=int((mktime(t)-yearStart)/60);
    t=localtime(&yearStart);
    if(currentYear==t->tm_year&&currentBias==bias)return cached;
    Tzi tzi{};
    char tzName[16];
    if(!strftime(tzName,sizeof tzName,"%Z",t))tzName[0]=0;
    currentYear=t->tm_year;currentBias=bias;
    tzi.bias=bias;
    t->tm_isdst=0;t->tm_mday=1;t->tm_mon=t->tm_hour=t->tm_min=t->tm_sec=t->tm_wday=t->tm_yday=0;
    yearStart=mktime(t);
    t->tm_mday=t->tm_wday=t->tm_yday=0;t->tm_mon=12;t->tm_hour=23;t->tm_min=t->tm_sec=59;
    const time_t yearEnd=mktime(t);
    int isDst;time_t dlt=0,std_=0;
    time_t tmp=FindDstChange(yearStart,yearEnd,isDst);
    (isDst?dlt:std_)=tmp;
    tmp=FindDstChange(tmp,yearEnd,isDst);
    (isDst?dlt:std_)=tmp;
    if(!(dlt==std_||!dlt||!std_)) {
        tmp=dlt-tzi.bias*60;
        tzi.daylightBias=-60;tzi.daylightDate=FromTm(gmtime(&tmp));
        tmp=std_-tzi.bias*60-tzi.daylightBias*60;
        tzi.standardBias=0;tzi.standardDate=FromTm(gmtime(&tmp));
    }
    FindRegTzInfo(c,tzi,tzName,currentYear+1900);
    cached=tzi;
    return tzi;
}
// RegLoadMUIStringW(key, value, ..., system32): "@tzres.dll,-id" -> tzres.dll's string (LoadStringW, LANG_NEUTRAL)
void LoadMui(Win32Call& c,const std::u16string& key,const std::u16string& value,char16_t (&out)[32]) {
    uint32_t type=0;std::vector<uint8_t> data;
    if(!Win32RegQuery(c,HKLM,key,value,type,data)||(type!=1&&type!=2)||data.empty())return;
    std::u16string s(reinterpret_cast<const char16_t*>(data.data()),data.size()/2);
    while(!s.empty()&&s.back()==0)s.pop_back();
    if(s.empty()||s[0]!=u'@')return;
    const size_t comma=s.rfind(u',');
    if(comma==std::u16string::npos||comma+1>=s.size()||s[comma+1]!=u'-')return;
    if(s.substr(1,comma-1)!=u"tzres.dll")Stop("a MUI string from "+std::string(s.begin()+1,s.begin()+long(comma)));
    uint32_t id=0;for(size_t i=comma+2;i<s.size()&&s[i]>=u'0'&&s[i]<=u'9';++i)id=id*10+uint32_t(s[i]-u'0');
    const ResourceImage& r=WineDllResources("tzres.dll");
    uint32_t entry=0;
    if(FindResourceEntry(r,6,uint16_t((id>>4)+1),0,entry))Stop("tzres.dll has no string block for "+std::to_string(id));
    const uint8_t* p=r.at(ResourceAt<uint32_t>(r,entry));
    for(uint32_t k=0;k<(id&15);++k) {uint16_t n;std::memcpy(&n,p,2);p+=2+2*n;}
    uint16_t n;std::memcpy(&n,p,2);
    if(!n)Stop("tzres.dll string "+std::to_string(id)+" is empty");
    if(n>=32)Stop("tzres.dll string "+std::to_string(id)+" does not fit");  // ERROR_MORE_DATA: the name stays
    std::memcpy(out,p+2,2*n);out[n]=0;
}
// RtlTimeToTimeFields
struct Fields {int year,month,day,hour,minute,second,weekday;};
Fields TimeFields(int64_t t) {
    const int64_t secs=t/10000000,days=secs/86400,rem=secs%86400;
    Fields f{};
    f.hour=int(rem/3600);f.minute=int(rem%3600/60);f.second=int(rem%60);
    f.weekday=int((days+1)%7);  // 1601-01-01 was a Monday
    // the civil date (days since 1970-01-01 = days - 134774; H. Hinnant's civil_from_days)
    const int64_t z=days-134774+719468;
    const int64_t era=(z>=0?z:z-146096)/146097,doe=z-era*146097,yoe=(doe-doe/1460+doe/36524-doe/146096)/365;
    const int64_t doy=doe-(365*yoe+yoe/4-yoe/100),mp=(5*doy+2)/153;
    f.day=int(doy-(153*mp+2)/5+1);f.month=int(mp<10?mp+3:mp-9);f.year=int(yoe+era*400+(f.month<=2));
    return f;
}
int CompareTzDate(const Fields& tf,const SystemTime& cmp) {
    static const int lengths[12]={31,28,31,30,31,30,31,31,30,31,30,31};
    if(tf.month<cmp.month)return -1;
    if(tf.month>cmp.month)return 1;
    int limit;
    if(!cmp.year) {
        const int first=(6+cmp.dayOfWeek-tf.weekday+tf.day)%7+1;
        const int last=lengths[tf.month-1]+(tf.month==2&&(!(tf.year%4)&&(tf.year%100||!(tf.year%400))));
        limit=first+7*(cmp.day-1);
        if(limit>last)limit-=7;
    } else limit=cmp.day;
    limit=((limit*24+cmp.hour)*60+cmp.minute)*60;
    return ((tf.day*24+tf.hour)*60+tf.minute)*60+tf.second-limit;
}
uint32_t TimezoneId(Win32Call& c,const Tzi& info) {
    if(!info.daylightDate.month)return 0;
    if(info.standardDate.month==0||(info.standardDate.year==0&&(info.standardDate.day<1||info.standardDate.day>5||
                                                                 info.daylightDate.day<1||info.daylightDate.day>5))) {
        c.win.setLastError(87);return 0xffffffff;}
    timespec now;clock_gettime(CLOCK_REALTIME,&now);
    int64_t t=int64_t(now.tv_sec)*10000000+now.tv_nsec/100+116444736000000000ll;
    t-=info.bias*600000000ll;
    Fields tf=TimeFields(t);
    const int year=tf.year;
    tf=TimeFields(t-info.daylightBias*600000000ll);
    const bool beforeStandard=tf.year==year?CompareTzDate(tf,info.standardDate)<0:tf.year<year;
    tf=TimeFields(t-info.standardBias*600000000ll);
    const bool afterDaylight=tf.year==year?CompareTzDate(tf,info.daylightDate)>=0:tf.year>year;
    if(info.daylightDate.month<info.standardDate.month) {if(beforeStandard&&afterDaylight)return 2;}
    else if(beforeStandard||afterDaylight)return 2;
    return 1;
}
// GetDynamicTimeZoneInformation
uint32_t Dynamic(Win32Call& c,Tzi& info) {
    info=TimezoneInfo(c);
    const std::u16string key=u"Software\\Microsoft\\Windows NT\\CurrentVersion\\Time Zones\\"+std::u16string(info.keyName);
    LoadMui(c,key,u"MUI_Std",info.standardName);
    LoadMui(c,key,u"MUI_Dlt",info.daylightName);
    return TimezoneId(c,info);
}
}  // namespace

void RegisterWin32Timezone(std::map<std::string,Win32Handler>& h) {
    h["kernel32.dll!GetDynamicTimeZoneInformation"]=[](Win32Call& c){
        Tzi info;const uint32_t r=Dynamic(c,info);std::memcpy(reinterpret_cast<void*>(c.arg(0)),&info,sizeof info);c.ret(r);};
    h["kernel32.dll!GetTimeZoneInformation"]=[](Win32Call& c){
        Tzi info;const uint32_t r=Dynamic(c,info);std::memcpy(reinterpret_cast<void*>(c.arg(0)),&info,172);c.ret(r);};
}
}  // namespace tse
