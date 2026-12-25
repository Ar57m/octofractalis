#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

struct DensityProposal {
    static constexpr int side=16, cells=side*side, batch=8192;
    std::array<double,cells> score{}, probability{}, cdf{}, hits{}, trials{};
    DensityProposal(){probability.fill(1./cells);for(int i=0;i<cells;++i)cdf[i]=double(i+1)/cells;}
    int choose(double u) const {return std::min(cells-1,int(std::upper_bound(cdf.begin(),cdf.end(),u)-cdf.begin()));}
    double weight(int cell) const {return 1./(cells*probability[cell]);}
    void update(){
        double sum=0;
        for(int i=0;i<cells;++i){
            if(trials[i])score[i]=.5*score[i]+.5*hits[i]/trials[i];
            sum+=score[i];
        }
        double c=0;
        for(int i=0;i<cells;++i){
            probability[i]=.2/cells+.8*(sum>0?score[i]/sum:1./cells);
            cdf[i]=(c+=probability[i]);
        }
        cdf.back()=1;
        hits.fill(0);trials.fill(0);
    }
};
