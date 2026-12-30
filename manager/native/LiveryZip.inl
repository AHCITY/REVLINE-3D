// ZIPs are read in memory. Only one bounded design is decoded, never extracted.
namespace liveryZip {
constexpr size_t limit=32u<<20;
struct Writer {
    mz_zip_archive z{};
    Writer(){require(mz_zip_writer_init_heap(&z,0,0),"Cannot start ZIP.");}
    ~Writer(){mz_zip_writer_end(&z);}
    Writer(const Writer&)=delete;
    void add(const std::string& name,const std::string& data){
        require(mz_zip_writer_add_mem(&z,name.c_str(),data.data(),data.size(),0),"Cannot package "+name);
    }
    void save(const fs::path& path){
        void* raw=nullptr;size_t n=0;
        require(mz_zip_writer_finalize_heap_archive(&z,&raw,&n),"Cannot complete ZIP.");
        std::unique_ptr<void,decltype(&mz_free)> owner(raw,mz_free);
        require(n<=limit,"ZIP exceeds 32 MiB.");
        Temporary temp(path.parent_path());
        write(temp.dir/"export.zip",std::string((char*)raw,n));
        require(!fs::exists(path)&&median::replaceFile(temp.dir/"export.zip",path),"Cannot save ZIP.");
    }
};
std::string design(const std::string& bytes){
    struct Reader {mz_zip_archive z{};~Reader(){mz_zip_reader_end(&z);}} reader;
    auto z=&reader.z;
    require(bytes.size()<=limit&&mz_zip_reader_init_mem(z,bytes.data(),bytes.size(),0),"Invalid livery ZIP.");
    unsigned count=mz_zip_reader_get_num_files(z);
    require(count<=128,"Too many files in livery ZIP.");
    std::string result;
    for(unsigned i=0;i<count;++i){
        mz_zip_archive_file_stat s{};
        require(mz_zip_reader_file_stat(z,i,&s),"Damaged ZIP directory.");
        std::string name=s.m_filename;
        require(name.size()+1==mz_zip_reader_get_filename(z,i,nullptr,0),"Invalid ZIP filename.");
        for(auto& c:name)if(c>='A'&&c<='Z')c+='a'-'A';
        if(name.size()<9||name.compare(name.size()-9,9,".rvlivery"))continue;
        require(result.empty(),"Choose a ZIP with just one .rvlivery design.");
        require(!s.m_is_encrypted&&s.m_is_supported&&s.m_uncomp_size&&s.m_uncomp_size<=median::wrap::maxFile,"Unsupported or oversized design.");
        result.resize(size_t(s.m_uncomp_size));
        require(mz_zip_reader_extract_to_mem(z,i,result.data(),result.size(),0),"Damaged livery in ZIP.");
    }
    require(!result.empty(),"ZIP must contain one .rvlivery file.");
    return result;
}
fs::path destination(const fs::path& home,const std::string& title,bool kit){
    auto folder=home/"Exports";
    std::string label;
    for(char c:title.substr(0,title.find("  [MOD]"))){
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-')label+=c;
        else if(!label.empty()&&label.back()!=' ')label+=' ';
        if(label.size()==48)break;
    }
    while(!label.empty()&&label.back()==' ')label.pop_back();
    if(label.empty())label="Vehicle";
    for(auto part:{std::string(),std::string(kit?"Templates":"Liveries"),"Revline - "+label}){
        if(!part.empty())folder/=part;
        fs::create_directory(folder);require(plain(folder,true),"Invalid export directory.");
    }
    auto stem=label+(kit?" - Template":" - Livery");
    for(int n=1;n<=9999;++n){
        auto path=folder/(stem+(n==1?"":" ("+std::to_string(n)+")")+".zip");
        if(!fs::exists(path))return path;
    }
    throw std::runtime_error("Move older exports to make room.");
}
}