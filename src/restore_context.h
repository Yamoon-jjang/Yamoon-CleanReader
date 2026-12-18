// Contextual boundary score for homogeneous damaged regions without frequent
// explicit scene-change markers. Lexical evidence only, not content rewriting.
inline std::vector<U> contextualWords(V s,Lang l){
 if(l!=Lang::Korean)return foreignWords(s,l);
 std::vector<U> v;for(auto w:words(s))v.emplace_back(w);
 std::sort(v.begin(),v.end());v.erase(std::unique(v.begin(),v.end()),v.end());return v;
}
inline std::vector<double> contextScores(const U& s,const std::vector<Unit>& u,Lang l){
 size_t n=u.size();std::vector<std::vector<U>> w(n);std::map<U,int> freq;
 for(size_t i=0;i<n;++i){w[i]=contextualWords(V(s.data()+u[i].a,u[i].b-u[i].a),l);for(auto& k:w[i])++freq[k];}
 auto sim=[&](size_t a,size_t b){double z=0;size_t i=0,j=0;
  while(i<w[a].size()&&j<w[b].size()){if(w[a][i]==w[b][j]){auto& k=w[a][i];double wt=k.size()==1?.55:1.0;
    if(freq[k]>std::max<size_t>(3,n/5))wt*=.25;z+=wt;++i;++j;
   }else if(w[a][i]<w[b][j])++i;else ++j;}
  return std::min(z,3.0);
 };
 std::vector<double> out(n);
 for(size_t i=1;i<n;++i){
   V y(s.data()+u[i].a,u[i].b-u[i].a),x(s.data()+u[i-1].a,u[i-1].b-u[i-1].a);
   bool sh=l==Lang::Korean?shift(y):foreignShift(y,l),lk=l==Lang::Korean?link(y):foreignLink(y,l);
   double adj=sim(i-1,i),left=i>=2?sim(i-2,i):0,right=i+1<n?sim(i-1,i+1):0;
   double next=i+1<n?sim(i,i+1):0,prev=i>=2?sim(i-2,i-1):0;
   // New topic supported by its own subsequent sentence, rather than by a
   // mere absence of identical words. Avoid over-weighting repeated names.
   double continuity=adj+std::max(left,right)*.65;
   double contrast=std::max(0.0,std::min(prev,next)-continuity);
   double z=.15+contrast*.9-continuity*1.3-(lk?.8:0);
   if(l==Lang::Korean){auto tx=topic(x),ty=topic(y);if(!tx.empty()&&tx==ty)z-=1.2;}
   if(sh)z+=6;
   out[i]=z;
 }
 return out;
}
inline std::vector<char> contextualBreaks(const U& s,const std::vector<Unit>& u,Lang l){
 auto score=contextScores(s,u,l);size_t n=u.size();
 std::vector<double>dp(n+1,-1e30);std::vector<size_t>prev(n+1);dp[0]=0;
 // Soft readability prior only; direct strong topic transitions override.
 for(size_t j=1;j<=n;++j)for(size_t i=j;i>0;){--i;if(j-i>12)break;auto ch=u[j-1].b-u[i].a;
    double val=dp[i]+(i?score[i]:0.0);
    for(size_t k=i+1;k<j;++k)val-=std::max(0.0,score[k])*.8;
    if(j-i==1)val-=.9;
    if(ch>size_t(l==Lang::English?600:270))val-=double(ch-size_t(l==Lang::English?600:270))*.012;
    if(j-i>5)val-=double(j-i-5)*.4;
    if(val>dp[j]){dp[j]=val;prev[j]=i;}
 }
 std::vector<char>br(n);for(size_t j=n;j>0;j=prev[j])if(prev[j])br[prev[j]]=1;
 return br;
}
