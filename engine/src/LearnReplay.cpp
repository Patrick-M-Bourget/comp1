#include "comp1/learn/Decision.h"
#include <comp1/Engine.h>
#include <comp1/TransferCurve.h>
#include "Character.h"
#include <plugkit/OutputLevelTap.h>
#include <algorithm>
// Worker-only replay. Verify the detector sample maxima against actual Engine telemetry.
namespace comp1::learn {
int replayProfile(float* x,int n,int rate,int split,const Settings& s,double* samples,double* runs,const Stop& stop,float* right){
 checkpoint(stop);
 comp1::Engine engine;
 engine.prepare(rate,512,right?2:1);engine.setSettings(s);
 comp1::CharacterDetector detector,other;detector.prepare(rate);if(right)other.prepare(rate);
 plugkit::OutputLevelTap meter;meter.prepare(rate);
 auto curve=comp1::clean::curveOf(s);auto timing=comp1::clean::timing(s.attackMs,s.releaseMs,s.holdMs,rate);
 int pattern[]={1,15,31,509,83,7,217};int j=0,b=0,m=0;
 for(int i=0;i<n;i+=16){
   if(i%256==0)checkpoint(stop);
   detector.startRun(s.releaseMs,false);
   if(right)other.startRun(s.releaseMs,false);
   for(int k=i;k<std::min(i+16,n);k++){
    samples[k]=detector.process(comp1::characters[0],s.detectionSource,x[k],curve,timing);
    // Compressor::askGains with full stereo link. Advance BOTH states.
    if(right)samples[k]=std::max(samples[k],other.process(comp1::characters[0],s.detectionSource,right[k],curve,timing));
   }
   if(i+16<=n){
    meter.process(x+i,16);auto v=meter.read();runs[i/16*6+4]=v.peakDb;runs[i/16*6+5]=v.rmsDb;
   }
 }
 while(j<n){
  checkpoint(stop);
  int count=std::min(n-j,split?pattern[b++%7]:256);float* p[]={x+j,right?right+j:nullptr};
  engine.process({p,right?2:1,count});comp1::LevelRecord a[64];int len=engine.readLevels(a,64);
  for(int k=0;k<len;k++,m++){
   auto r=runs+6*m;r[0]=a[k].inputDb;r[1]=a[k].detectionLevelDb;r[2]=a[k].gainReductionDb;r[3]=a[k].outputDb;
  }
  j+=count;
 }
 return m;
}
int replayTrace(float* x,int n,int rate,int split,double threshold,double ratio,double* samples,double* runs,const Stop& stop,float* right){
 Settings s;s.thresholdDb=threshold;s.ratio=ratio;
 return replayProfile(x,n,rate,split,s,samples,runs,stop,right);
}
} // namespace comp1::learn
