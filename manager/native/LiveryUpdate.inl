// Stage every choice before installing. A failed package transaction restores
// the old design files. Successful removals remain recoverable in Archive.
struct LiveryUpdate {
    std::string before,after;
    bool keep=true;
};
inline void applyDesignChoices(const std::vector<LiveryUpdate>& updates,const fs::path& designs,
                               const fs::path& archive,const std::function<void()>& install){
    if(updates.empty()){install();return;}
    require(plain(designs,true)&&plain(archive,true),"Invalid livery or archive directory");
    Temporary work(archive);
    auto backup=archive/("Designs-"+work.dir.filename().u8string());
    require(fs::create_directory(backup),"Cannot archive liveries");
    std::vector<fs::path> moved,created;
    try{
        for(auto& item:updates){
            if(item.keep&&item.before==item.after)continue;
            auto old=designs/(item.before+".rvlivery"),next=designs/(item.after+".rvlivery");
            auto original=read(old,wrap::maxFile);
            if(item.keep){
                auto data=wrap::unpack(item.before,original);
                write(work.dir/next.filename(),wrap::pack(item.after,data));
            }
            for(auto& file:{old,next}){
                if(!fs::exists(file))continue;
                require(plain(file),"Linked livery cannot be replaced");
                fs::rename(file,backup/file.filename());moved.push_back(file);
            }
            if(item.keep){fs::rename(work.dir/next.filename(),next);created.push_back(next);}
        }
        install();
    }catch(...){
        for(auto& file:created)fs::rename(file,work.dir/file.filename());
        for(auto& file:moved)fs::rename(backup/file.filename(),file);
        throw;
    }
    if(moved.empty())fs::remove(backup);
}
