#pragma once
#include <sstream>
#include <string>
#include <algorithm>
#include <cctype>

namespace median {
inline std::string modProblem(const std::string& report){
    std::istringstream lines(report);
    std::string line,result;
    while(std::getline(lines,line)){
        if(line.rfind("SKIP ",0)==0){
            auto end=line.find(' ',5);
            if(end!=line.npos)line=line.substr(5,end-5)+" / "+line.substr(end+1);
        }else if(line.rfind("ERROR ",0)==0)line.erase(0,6);
        else continue;
        if(!result.empty())result+='\n';
        result+=line;
    }
    if(result.empty())result=report;
    if(result.find("Next step:")!=result.npos)return result;
    auto lower=result;
    std::transform(lower.begin(),lower.end(),lower.begin(),[](unsigned char c){return char(std::tolower(c));});
    auto has=[&](const char* key){return lower.find(key)!=lower.npos;};
    const char* hint="Disable the affected package and retry. Check its mod.ini and referenced files in Workshop > Validate.";
    if(has("conflict")||has("override")||has("both write")||has("already set"))
        hint="Enable only one of the conflicting packages, then run Check library again.";
    else if(has("cycle")||has("circular"))hint="Break the dependency cycle in mod.ini. Check requires and load order for the listed packages.";
    else if(has("requires")||has("dependency")||has("missing package")||has("version"))
        hint="Check the required game and mod versions. Install the matching dependency or disable the package that needs it.";
    else if(has("missing")||has("unreadable")||has("linked")||has("cannot open"))
        hint="Restore the named file from the original package. Match the filename and case in mod.ini and avoid linked paths.";
    else if(has("budget")||has("limit")||has("too many")||has("exceeds"))
        hint="Reduce the listed asset size or count. For a combined limit, disable a large package and retry.";
    else if(has("launch cache")||has("changed on disk"))
        hint="Refresh the library and retry Play. If the launch cache is invalid, move only the named cache file out of Packages.";
    else if(has("folder")||has("package id"))
        hint="Match the package folder to id in mod.ini. Use a lowercase ID and put mod.ini directly inside it.";
    return result+"\nNext step: "+hint;
}
}