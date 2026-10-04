// Installed server token roots69380/68420/68490/68e50/687f0; native object ownership is shared.
#pragma once
#include "input_objects.h"
#include <array>
#include <cstdint>
#include <functional>

namespace tse::boot {
struct InputTokenState {
    uint64_t& previousLuid;
    std::array<uint8_t,28>& localUserSid;
    uint64_t ops;
    InputObjectState objects;
};
struct InputTokenServices {
    InputObjectServices objects;
    std::function<uint32_t()> userId;
    std::function<int32_t(uint64_t descriptor,uint32_t bytes)> validDescriptor;
    std::function<int32_t(uint64_t object,uint64_t descriptor,uint32_t information,uint64_t token)> setDescriptor;
    std::function<uint64_t(const char* path,const char* mode)> openFile;
    std::function<uint64_t(void* buffer,uint64_t size,uint64_t count,uint64_t file)> readFile;
    std::function<int32_t(uint64_t file)> closeFile;
    std::function<uint64_t(const char* text,char** end,int32_t base)> parseUnsigned;
    std::function<int32_t()> errorNumber;
    std::function<const char*(int32_t error)> errorString;
    std::function<void(const char* format,const char* error)> logError;
};
struct InputTokenRequest {
    uint32_t primary,session;
    uint64_t userSid,groups;
    uint32_t groupCount;
    uint64_t privileges;
    uint32_t privilegeCount;
    uint64_t defaultDacl,modifiedId;
    uint32_t primaryGroup,impersonation,elevation;
};
class InputTokenStorage {
public:
    InputTokenStorage();
    InputTokenState state(uint64_t ops,InputObjectState objects);
private:
    uint64_t previousLuid_=1000;
    std::array<uint8_t,28> localUserSid_;
};
uint64_t createInputDefaultDacl(InputTokenState&,InputTokenServices&);
uint64_t createInputToken(InputTokenRequest,InputTokenState&,InputTokenServices&);
int32_t assignInputTokenLabel(uint64_t token,uint64_t sid,InputTokenState&,InputTokenServices&);
uint64_t createInputAdminToken(uint32_t primary,uint32_t impersonation,uint32_t elevation,uint32_t session,
                               InputTokenState&,InputTokenServices&);
void initializeInputUserSid(InputTokenState&,InputTokenServices&);
// Installed688f0/682a0 and3e530→3dbe0/68b20; bind these exact providers in InputTokenServices.
int32_t validInputSecurityDescriptor(uint64_t descriptor,uint32_t bytes);
//3dbe0 returns a newly owned descriptor; the caller retains previous ownership.
uint64_t mergeInputSecurityDescriptor(uint64_t descriptor,uint64_t previous,uint32_t information,uint64_t token,
                                     InputObjectState&,InputObjectServices&);
int32_t setInputSecurityDefaults(uint64_t object,uint64_t descriptor,uint32_t information,uint64_t token,
                                 InputObjectState&,InputObjectServices&);
// Token ops+90/+a0:68290 returns the real intrusive head;68370 frees token payload only.
uint64_t inputTokenKernelObjectList(uint64_t token);
// Installed69cd0 reads the session u32 at+a4; impersonation is+b0.
uint32_t inputTokenSessionId(uint64_t token);
void destroyInputToken(uint64_t token,uint64_t actualTokenOps,InputObjectServices&);
}
