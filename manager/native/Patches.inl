// Only acknowledge the exact source change shipped in this game build.
// A filename or a matching hunk inside a larger diff is insufficient.
bool bundledGarageFix(std::string source){
    if(source.rfind("\xef\xbb\xbf",0)==0)source.erase(0,3);
    for(size_t pos=0;(pos=source.find("\r\n",pos))!=source.npos;)source.erase(pos,1);
    while(!source.empty()&&source.back()=='\n')source.pop_back();
    return source==R"diff(diff --git a/src/World.cpp b/src/World.cpp
index f00bd91..e8b01f6 100644
--- a/src/World.cpp
+++ b/src/World.cpp
@@ -1439,6 +1439,7 @@ void WorldRenderer::draw(const RoadView& view,int width,int height) {
     glDisable(GL_LIGHTING);
     glShadeModel(GL_SMOOTH);
     glDepthFunc(GL_LEQUAL);
+    glEnable(GL_DEPTH_TEST);
     glMatrixMode(GL_PROJECTION);
     glLoadIdentity();
     constexpr double nearClip=.085;)diff";
}

// A finite instruction language. Compile once into the existing checked
// manifest rather than exposing callbacks, the filesystem or a native VM.
void checkPatchType(const std::string& source){
    require(source.rfind("diff --git",0)!=0&&source.rfind("--- ",0)!=0&&source.rfind("From ",0)!=0,
            "This Git diff edits source files. It needs a matching rebuilt game or manager. Ask the author for a compiled update or a REVLINE-PATCH 1 package.");
}
Patch compilePatch(const std::string& source){
    checkPatchType(source);
    if(source.rfind("\xef\xbb\xbf",0)==0){
        require(source.size()<=8192,"Patch must fit in 8 KiB.");
        return compilePatch(source.substr(3));
    }
    require(!source.empty()&&source.size()<=8192,"Patch must fit in 8 KiB.");
    for(unsigned char c:source)require(c>=32||c=='\r'||c=='\n',"Invalid patch character.");
    std::istringstream input(source);
    std::string line;
    require(std::getline(input,line)&&trim(line)=="REVLINE-PATCH 1","Expected REVLINE-PATCH 1.");
    Patch out;
    out.source=source;
    std::string game,body,author;
    std::set<std::string> caps;
    int count=0;
    while(std::getline(input,line)){
        line=trim(line);
        if(line.empty()||line[0]=='#')continue;
        require(line.size()<=240&&line.find('\r')==line.npos,"Invalid or oversized patch line.");
        auto space=line.find(' ');
        require(space!=line.npos,"Missing patch argument.");
        auto op=line.substr(0,space),arg=trim(line.substr(space+1));
        if(op=="id"&&out.id.empty()){require(token(arg)&&arg.size()<=36,"Invalid patch ID.");out.id="patch."+arg;continue;}
        if(op=="version"&&out.version.empty()){out.version=arg;continue;}
        if(op=="author"&&author.empty()){
            require(!arg.empty()&&arg.size()<=64,"Invalid author.");
            author=arg;continue;
        }
        if(op=="game"&&game.empty()){game=arg;continue;}
        require(++count<=24,"Maximum 24 patch commands.");
        if(op=="readout"){
            caps.insert("manager");
            body+="manager.readout="+arg+"\n";
        }else if(op=="draw"||op=="when"){
            std::string condition;
            if(op=="when"){
                auto end=arg.find(' ');
                require(end!=arg.npos,"Expected when field,low,high layer,...");
                condition=","+arg.substr(0,end);
                arg=trim(arg.substr(end+1));
                require(std::count(condition.begin(),condition.end(),',')==3,"Invalid condition.");
            }
            require(std::count(arg.begin(),arg.end(),',')==9,"Use ten element arguments.");
            caps.insert("hud");
            body+="element="+arg+condition+"\n";
        }else if(op=="set"){
            auto key=arg.substr(0,arg.find('='));
            static const std::map<std::string,std::string> allowed={
                {"accent","hud"},{"redline","hud"},{"dial_scale","hud"},{"dial_side","hud"},
                {"sky","environment"},{"asphalt","environment"},{"foliage","environment"},
                {"manager.decal_size","manager"},{"fps_limit","performance"},{"draw_scale","performance"}};
            require(allowed.count(key)&&arg.find('=')!=arg.npos,"Unsupported patch setting.");
            caps.insert(allowed.at(key));
            body+=arg+"\n";
        }else throw std::runtime_error("Unsupported or repeated patch instruction: "+op);
        out.review+="\n"+line;
    }
    require(!out.id.empty()&&!out.version.empty()&&!game.empty()&&count,"Supply id, version, game and commands.");
    out.manifest="api=3\nid="+out.id+"\nversion="+out.version+"\ngame="+game+"\nx.type=Patch\ncapabilities=";
    for(auto& cap:caps){if(out.manifest.back()!='=')out.manifest+=',';out.manifest+=cap;}
    out.manifest+="\n"+body;
    if(!author.empty())out.manifest+="author="+author+"\n";
    median::parseManifest(out.manifest);
    out.review="Author (unverified): "+(author.empty()?std::string("Unknown"):author)+"\n"+out.id+"  v"+out.version+"   /   Revline "+game+"\n"+out.review;
    return out;
}
void Library::applyPatch(const Patch& data,bool rollback){
    applyPatches({data},rollback);
}
void Library::applyPatches(const std::vector<Patch>& patches,bool rollback){
    require(!patches.empty()&&patches.size()<=median::maxActivePackages,"Invalid patch count.");
    Temporary stage(home);
    auto selection=active;
    Names ids;
    for(auto& data:patches){
        auto patch=compilePatch(data.source);
        auto id=patch.id;
        require(std::find(ids.begin(),ids.end(),id)==ids.end(),"Repeated patch ID: "+id);
        ids.push_back(id);
        auto dest=stage.dir/"new"/id;
        mkdirSafe(dest);
        write(dest/"mod.ini",patch.manifest);
        write(dest/"patch.txt",patch.source);
        inspect(dest);
        require(items.count(id)||!existsEntry(root/id),"Refresh the library before patching.");
        if(items.count(id)){
            auto old=root/id;
            require(plain(old,true)&&plain(old/"patch.txt")&&plain(old/"mod.ini"),"Cannot replace a non-patch package.");
            auto prior=compilePatch(read(old/"patch.txt",8192));
            require(prior.id==id&&prior.manifest==read(old/"mod.ini",median::maxManifestBytes),
                    "Patch changed outside Manager. Refresh and check its files.");
            if(!rollback){
                require(patch.version!=prior.version,"Choose a different patch version.");
                write(dest/"previous.txt",prior.source);
            }
        }
        // Only new installs opt in. Updates and rollbacks retain the user selection.
        if(!items.count(id)&&!rollback)selection.push_back(id);
    }
    transact(ids,&stage,selection);
}
void Library::rollbackPatch(const std::string& id){
    require(token(id)&&items.count(id)&&id.rfind("patch.",0)==0,"Select an installed patch.");
    auto folder=root/id;
    require(plain(folder,true)&&plain(folder/"patch.txt"),"Missing patch source.");
    auto current=compilePatch(read(folder/"patch.txt",8192));
    require(current.id==id&&current.manifest==read(folder/"mod.ini",median::maxManifestBytes),"Patch was edited.");
    if(!existsEntry(folder/"previous.txt")){remove(id);return;}
    auto prior=compilePatch(read(folder/"previous.txt",8192));
    require(prior.id==id,"Backup belongs to a different patch.");
    applyPatch(prior,true);
}
