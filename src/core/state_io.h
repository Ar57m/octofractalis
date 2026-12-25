#pragma once
#include "camera_tools.h"
#include "ext/lodepng.h"
#include <algorithm>
#include <chrono>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

inline constexpr bool endsWith(const char* expr, const char* token) {
    // 1. Calculate length of expr and token
    int exprLen = 0;
    while (expr[exprLen] != '\0') exprLen++;

    int tokenLen = 0;
    while (token[tokenLen] != '\0') tokenLen++;

    // 2. If token is longer than expr, it cannot be a suffix
    if (tokenLen > exprLen) return false;

    // 3. Compare from the offset
    int startPos = exprLen - tokenLen;
    for (int i = 0; i < tokenLen; ++i) {
        if (expr[startPos + i] != token[i]) {
            return false;
        }
    }

    return true;
}
inline bool endsWith(const std::string& str, const char* token) {
    return endsWith(str.c_str(), token);
}

inline std::string SaveState(const AppState& state, const std::string& filename = "", const bool saveJson = false) {
    std::ostringstream ss;
    ss << std::setprecision(17);
    auto exact=exactValues(state);

    auto escapeString = [](const std::string& s) -> std::string {
        std::string out;
        out.reserve(s.size());
        for (char c : s) {
            switch (c) {
                case '\\': out += "\\\\"; break;
                case '"':  out += "\\\""; break;
                case '\n': out += "\\n";  break;
                case '\r': out += "\\r";  break;
                case '\t': out += "\\t";  break;
                default:   out += c;      break;
            }
        }
        return out;
    };

    ss << "{\n";
    ss << "  \"mode\": " << state.mode << ",\n";
    ss << "  \"renderType\": " << static_cast<int>(state.render_type) << ",\n";
    ss << "  \"nativeBits\": " << state.nativeBits << ",\n";
    ss << "  \"previewPercent\": " << state.previewPercent << ",\n";
    ss << "  \"aspectWidth\": " << state.aspectWidth << ",\n";
    ss << "  \"aspectHeight\": " << state.aspectHeight << ",\n";
    ss << "  \"fractionBits\": " << state.exact.fractionBits << ",\n";
    ss << "  \"orbitViewportSample\": " << (state.orbit.viewportSample?"true":"false") << ",\n";
    ss << "  \"orbitProgressive\": " << (state.orbit.progressive?"true":"false") << ",\n";
    ss << "  \"orbitSamples\": " << state.orbit.samples << ",\n";
    ss << "  \"orbitBurnIn\": " << state.orbit.burnIn << ",\n";
    ss << "  \"orbitFilter\": " << state.orbit.filter << ",\n";
    ss << "  \"orbitSeed\": " << state.orbit.seed << ",\n";
    ss << "  \"orbitGamma\": " << state.orbit.gamma << ",\n";
    ss << "  \"orbitExposure\": " << state.orbit.exposure << ",\n";
    ss << "  \"ifsChains\": " << state.orbit.ifsChains << ",\n";
    ss << "  \"ifsColor\": " << state.orbit.ifsColor << ",\n";
    ss << "  \"ifsSampling\": " << state.orbit.ifsSampling << ",\n";
    ss << "  \"ifsPeakTone\": " << (state.orbit.ifsPeakTone?"true":"false") << ",\n";
    ss << "  \"ifsFlameDynamics\": " << (state.orbit.ifsFlameDynamics?"true":"false") << ",\n";
    ss << "  \"lightWorldSample\": " << (state.orbit.lightWorldSample?"true":"false") << ",\n";
    ss << "  \"ifsWeights\": [";
    for(int i=0;i<4;++i)ss << (i?", ":"") << state.orbit.ifsWeights[i];
    ss << "],\n  \"ifsColors\": [";
    for(int i=0;i<4;++i)ss << (i?", ":"") << state.orbit.ifsColors[i];
    ss << "],\n  \"ifsFinal\": \"" << escapeString(state.orbit.ifsFinal) << "\",\n";
    ss << "  \"adaptiveBuddha\": " << (state.orbit.adaptiveBuddha?"true":"false") << ",\n";
    ss << "  \"whitePercentile\": " << state.orbit.whitePercentile << ",\n";
    ss << "  \"vibrancy\": " << state.orbit.vibrancy << ",\n";
    ss << "  \"expressions\": [";
    for (int i = 0; i < 4; ++i) {
        if (i > 0) ss << ", ";
        ss << "\"" << escapeString(state.expressionStorage[i]) << "\"";
    }
    ss << "],\n";
    ss << "  \"iterations\": " << state.iterations << ",\n";
    ss << "  \"escapeRadius\": " << ((state.exact.fractionBits || !state.exact.radius.empty()) ? "\"" + escapeString(exact.radius) + "\"" : decimalDouble(state.escapeRadius)) << ",\n";
    ss << "  \"isJulia\": " << (state.isJulia ? "true" : "false") << ",\n";
    ss << "  \"fastMode\": " << (state.fastMode ? "true" : "false") << ",\n";
    ss << "  \"showLake\": " << (state.showLake ? "true" : "false") << ",\n";
    ss << "  \"ignore_it\": " << (state.ignore_it ? "true" : "false") << ",\n";
    ss << "  \"offsetX\": " << ((state.exact.fractionBits || !state.exact.x.empty()) ? "\"" + escapeString(exact.x) + "\"" : decimalDouble(state.offsetX)) << ",\n";
    ss << "  \"offsetY\": " << ((state.exact.fractionBits || !state.exact.y.empty()) ? "\"" + escapeString(exact.y) + "\"" : decimalDouble(state.offsetY)) << ",\n";
    ss << "  \"zoom\": " << ((state.exact.fractionBits || !state.exact.zoom.empty()) ? "\"" + escapeString(exact.zoom) + "\"" : decimalDouble(state.zoom)) << ",\n";
    ss << "  \"renderWidth\": " << state.renderWidth << ",\n";
    ss << "  \"renderHeight\": " << state.renderHeight << ",\n";
    ss << "  \"renderResMultiplier\": " << state.renderResMultiplier << ",\n";
    ss << "  \"lakeGradCount\": " << state.lakeGradCount << ",\n";
    ss << "  \"outGradCount\": " << state.outGradCount << ",\n";
    ss << "  \"filename\": \"" << escapeString(filename) << "\",\n";

    auto writeArray = [&](const std::string& key, const auto* arr, size_t count, bool last = false, bool asHex = false) {
        ss << "  \"" << key << "\": [";
        for (size_t i = 0; i < count; ++i) {
            if (i > 0) ss << ", ";
            if (asHex) {
                uint32_t color = std::min<uint32_t>(arr[i], 0xffffff);
                ss << "\"0x" << std::setfill('0') << std::setw(6) << std::hex << color << "\"";
                ss << std::dec << std::setfill(' ');
            } else {
                ss << std::dec << arr[i];
            }
        }
        ss << "]" << (last ? "\n" : ",\n");
    };

    auto writeCoordinates=[&](const char* name,const auto& values,const auto& original,const auto* approx){
        ss<<"  \""<<name<<"\": [";
        for(int i=0;i<8;++i){
            if(i)ss<<", ";
            if(state.exact.fractionBits||!original[i].empty())ss<<"\""<<escapeString(values[i])<<"\"";
            else ss<<decimalDouble(approx[i]);
        }
        ss<<"],\n";
    };
    writeCoordinates("juliaC",exact.c,state.exact.c,state.juliaC);
    writeCoordinates("zInit",exact.z,state.exact.z,state.zInit);
    writeArray("seedOut", state.seedOut.data(), state.seedOut.size(), false, true);
    writeArray("seedLake", state.seedLake.data(), state.seedLake.size(), true, true);
    ss << "}";

    std::string result = ss.str();
    if (!filename.empty() && saveJson) {
        std::ofstream f(filename);
        if (f.is_open()) f << result;
    }

    return result;
}

inline bool LoadState(AppState& destination, std::string input, bool isPath = true) {
    AppState state;
    std::string content;
    if (isPath) {
        std::ifstream f(input);
        if (!f.is_open()) return false;
        content.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    } else {
        content = std::move(input);
    }

    const auto first=content.find_first_not_of(" \t\r\n"),last=content.find_last_not_of(" \t\r\n");
    if(first==std::string::npos||content[first]!='{'||content[last]!='}')return false;
    auto parseInt=[](const std::string& text){size_t end=0;int v=std::stoi(text,&end);if(end!=text.size())throw std::invalid_argument("invalid integer");return v;};
    auto parseSeed=[](const std::string& text){size_t end=0;auto v=std::stoull(text,&end);if(text.empty()||text[0]=='-'||end!=text.size()||v>UINT32_MAX)throw std::invalid_argument("invalid seed");return uint32_t(v);};
    auto parseBool=[](const std::string& text){if(text=="true"||text=="1")return true;if(text=="false"||text=="0")return false;throw std::invalid_argument("invalid boolean");};
    auto parseColorItem = [](std::string item) -> uint32_t {
        size_t f = item.find_first_not_of(" \t\r\n\"");
        if (f == std::string::npos) return 0;
        size_t l = item.find_last_not_of(" \t\r\n\"");
        item = item.substr(f, l - f + 1);

        try {
            if (item.size() > 2 && item[0] == '0' && (item[1] == 'x' || item[1] == 'X')) {
                return static_cast<uint32_t>(std::stoul(item, nullptr, 16));
            }
            return static_cast<uint32_t>(std::stoul(item, nullptr, 10));
        } catch (...) {
            return 0;
        }
    };

    auto parseQuotedStrings = [](const std::string& text) -> std::vector<std::string> {
        std::vector<std::string> result;
        size_t pos = 0;
        while (pos < text.size()) {
            size_t start = text.find('"', pos);
            if (start == std::string::npos) break;

            std::string out;
            bool escaped = false;
            size_t i = start + 1;
            while (i < text.size()) {
                char c = text[i++];
                if (escaped) {
                    switch (c) {
                        case 'n':  out += '\n'; break;
                        case 'r':  out += '\r'; break;
                        case 't':  out += '\t'; break;
                        case '\\': out += '\\'; break;
                        case '"':  out += '"';  break;
                        default:   out += '\\'; out += c; break;
                    }
                    escaped = false;
                } else if (c == '\\') {
                    escaped = true;
                } else if (c == '"') {
                    break;
                } else {
                    out += c;
                }
            }
            result.push_back(out);
            pos = i;
        }
        return result;
    };

    auto splitNumericArray = [](const std::string& text) -> std::vector<std::string> {
        std::vector<std::string> result;
        std::stringstream ss(text);
        std::string item;
        while (std::getline(ss, item, ',')) {
            size_t f = item.find_first_not_of(" \t\r\n\"");
            if (f != std::string::npos) {
                size_t l = item.find_last_not_of(" \t\r\n\"");
                result.push_back(item.substr(f, l - f + 1));
            }
        }
        return result;
    };

    auto findMatchingBracket = [](const std::string& str, size_t start) -> size_t {
        if (start >= str.size() || str[start] != '[') return std::string::npos;
        bool inString = false;
        bool escaped = false;
        for (size_t i = start + 1; i < str.size(); ++i) {
            char c = str[i];
            if (inString) {
                if (escaped) escaped = false;
                else if (c == '\\') escaped = true;
                else if (c == '"') inString = false;
            } else {
                if (c == '"') inString = true;
                else if (c == ']') return i;
            }
        }
        return std::string::npos;
    };

    bool legacyReference=false,legacyStrict=false,explicitDynamics=false,explicitFixed=false,explicitSampling=false,oldFixedC=false;
    size_t pos = 0;
    while (pos < content.size()) {
        size_t quote1 = content.find('"', pos);
        if (quote1 == std::string::npos) break;
        size_t quote2 = content.find('"', quote1 + 1);
        if (quote2 == std::string::npos) return false;

        std::string key = content.substr(quote1 + 1, quote2 - quote1 - 1);

        size_t colon = content.find(':', quote2 + 1);
        if (colon == std::string::npos) return false;

        size_t valStart = content.find_first_not_of(" \t\r\n", colon + 1);
        if (valStart == std::string::npos) return false;

        if (content[valStart] == '[') {
            size_t valEnd = findMatchingBracket(content, valStart);
            if (valEnd == std::string::npos) return false;

            std::string arrayContent = content.substr(valStart + 1, valEnd - valStart - 1);

            if (key == "expressions") {
                auto exprs = parseQuotedStrings(arrayContent);
                for(auto& expression:state.expressionStorage) expression.clear();
                for (size_t i = 0; i < 4 && i < exprs.size(); ++i) {
                    state.expressionStorage[i] = exprs[i];

                }
            } else if(key=="ifsWeights"||key=="ifsColors"){
                auto items=splitNumericArray(arrayContent);if(items.size()!=4)return false;
                auto& target=key=="ifsWeights"?state.orbit.ifsWeights:state.orbit.ifsColors;
                try{for(int i=0;i<4;++i)target[i]=decimalApprox(items[i]);}catch(...){return false;}
            } else if (key == "juliaC") {
                auto items = splitNumericArray(arrayContent);
                for (size_t i = 0; i < 8 && i < items.size(); ++i) {
                    try { state.exact.c[i]=items[i]; state.juliaC[i] = decimalApprox(items[i]); } catch (...) { return false; }
                }
            } else if (key == "zInit") {
                auto items = splitNumericArray(arrayContent);
                for (size_t i = 0; i < 8 && i < items.size(); ++i) {
                    try { state.exact.z[i]=items[i]; state.zInit[i] = decimalApprox(items[i]); } catch (...) { return false; }
                }
            } else if (key == "seedOut" || key == "seedLake") {
                auto items = splitNumericArray(arrayContent);
                std::vector<uint32_t>& target = (key == "seedOut") ? state.seedOut : state.seedLake;
                int count = std::max(2, std::min(static_cast<int>(items.size()), 32));
                target.resize(count);
                int i = 0;
                for (const auto& item : items) {
                    if (i >= count) break;
                    target[i] = parseColorItem(item);
                    ++i;
                }
                while (i < count) {
                    target[i] = (i > 0) ? target[i - 1] : 0x000000;
                    ++i;
                }
            }
            pos = valEnd + 1;
        } else {
            size_t valEnd;
            if(content[valStart]=='"'){
                valEnd=valStart+1;while(valEnd<content.size()){if(content[valEnd]=='\\'){valEnd+=2;continue;}if(content[valEnd++]=='"')break;}
            }else valEnd=content.find_first_of(",}", valStart);
            if (valEnd == std::string::npos) valEnd = content.size();

            std::string val = content.substr(valStart, valEnd - valStart);
            size_t f = val.find_first_not_of(" \t\r\n\"");
            if (f != std::string::npos) {
                size_t l = val.find_last_not_of(" \t\r\n\",}");
                val = val.substr(f, l - f + 1);
            }

            try {
                if (key == "offsetX") {state.exact.x=val; state.offsetX=decimalApprox(val);}
                else if (key == "offsetY") {state.exact.y=val; state.offsetY=decimalApprox(val);}
                else if (key == "zoom") {state.exact.zoom=val; state.zoom=decimalApprox(val);}
                else if (key == "iterations") state.iterations = parseInt(val);
                else if (key == "renderHeight") state.renderHeight = parseInt(val);
                else if (key == "renderWidth") state.renderWidth = parseInt(val);
                else if (key == "renderResMultiplier") state.renderResMultiplier = parseInt(val);
                else if (key == "lakeGradCount") state.lakeGradCount = parseInt(val);
                else if (key == "outGradCount") state.outGradCount = parseInt(val);
                else if (key == "escapeRadius") {state.exact.radius=val;state.escapeRadius=decimalApprox(val);}
                else if (key == "isJulia") state.isJulia = parseBool(val);
                else if (key == "fastMode") state.fastMode = parseBool(val);
                else if (key == "showLake") state.showLake = parseBool(val);
                else if (key == "ignore_it") state.ignore_it = parseBool(val);
                else if (key == "mode") state.mode = parseInt(val);
                else if (key == "renderType") {int type=parseInt(val);if(type<0||type>3)return false;state.render_type=static_cast<RenderType>(type);}
                else if (key=="nativeBits")state.nativeBits=parseInt(val);
                else if (key=="previewPercent")state.previewPercent=parseInt(val);
                else if (key=="aspectWidth")state.aspectWidth=parseInt(val);
                else if (key=="aspectHeight")state.aspectHeight=parseInt(val);
                else if (key=="fractionBits")state.exact.fractionBits=parseInt(val);
                else if (key=="orbitViewportSample")state.orbit.viewportSample=parseBool(val);
                else if (key=="orbitProgressive")state.orbit.progressive=parseBool(val);
                else if (key=="orbitSamples")state.orbit.samples=parseInt(val);
                else if (key=="orbitBurnIn")state.orbit.burnIn=parseInt(val);
                else if (key=="orbitFilter")state.orbit.filter=parseInt(val);
                else if (key=="orbitSeed")state.orbit.seed=parseSeed(val);
                else if (key=="orbitGamma")state.orbit.gamma=decimalApprox(val);
                else if (key=="orbitExposure")state.orbit.exposure=decimalApprox(val);
                else if (key=="ifsChains")state.orbit.ifsChains=parseInt(val);
                else if (key=="ifsColor")state.orbit.ifsColor=parseInt(val);
                else if (key=="ifsSampling"){state.orbit.ifsSampling=parseInt(val);explicitSampling=true;}
                else if (key=="ifsFixedC"){oldFixedC=parseBool(val);explicitFixed=true;}
                else if (key=="ifsFlameDynamics"){state.orbit.ifsFlameDynamics=parseBool(val);explicitDynamics=true;}
                else if (key=="ifsFlame"){(void)parseBool(val);}
                else if (key=="lightWorldSample")state.orbit.lightWorldSample=parseBool(val);
                else if (key=="ifsFinal"){auto v=parseQuotedStrings(content.substr(valStart,valEnd-valStart));if(v.size()!=1)return false;state.orbit.ifsFinal=v[0];}
                else if (key=="referenceChains"){state.orbit.ifsChains=parseInt(val);legacyReference=true;}
                else if (key=="referenceColor"){state.orbit.ifsColor=parseInt(val);legacyReference=true;}
                else if (key=="referenceSampling"){state.orbit.ifsSampling=parseInt(val);legacyReference=true;explicitSampling=true;}
                else if (key=="referenceIFS"){legacyStrict=parseBool(val);legacyReference=true;}
                else if (key=="referenceLegacyTone"){state.orbit.ifsPeakTone=parseBool(val);legacyReference=true;}
                else if (key=="ifsPeakTone"||key=="ifsLegacyTone")state.orbit.ifsPeakTone=parseBool(val);
                else if (key=="adaptiveBuddha")state.orbit.adaptiveBuddha=parseBool(val);
                else if (key=="whitePercentile")state.orbit.whitePercentile=decimalApprox(val);
                else if (key=="vibrancy")state.orbit.vibrancy=decimalApprox(val);
                else if(key=="expression"){auto v=parseQuotedStrings(content.substr(valStart,valEnd-valStart));if(!v.empty()){state.expressionStorage[0]=v[0];for(int i=1;i<4;++i)state.expressionStorage[i].clear();}}
            } catch (...) {return false;}

            pos = valEnd + 1;
        }
    }

    if(!explicitDynamics){
        if(legacyReference&&state.render_type==RenderType::IFS){
            state.orbit.ifsFlameDynamics=!(legacyStrict||state.isJulia);
            if(!explicitSampling)state.orbit.ifsSampling=0;
            if(legacyStrict&&state.orbit.ifsSampling==0)state.orbit.ifsSampling=1;
            if(legacyStrict&&state.orbit.ifsColor==2)state.orbit.ifsColor=0;
        }else if(explicitFixed){
            state.orbit.ifsFlameDynamics=!oldFixedC;
        }
    }else if(explicitFixed&&oldFixedC){
        state.orbit.ifsFlameDynamics=false;
    }
    for(int i=0;i<4;++i){
        double w=state.orbit.ifsWeights[i],c=state.orbit.ifsColors[i];
        if(!std::isfinite(w)||w<0||!std::isfinite(c)||(c!=-1&&(c<0||c>1)))return false;
    }
    if(state.orbit.ifsFinal.size()>=384)return false;
    if(state.render_type==RenderType::IFS){
        double sum=0;
        for(int i=0;i<4;++i)if(state.expressionStorage[i].find_first_not_of(" \t\r\n")!=std::string::npos)sum+=state.orbit.ifsWeights[i];
        if(!(sum>0)||!std::isfinite(sum))return false;
    }
    if((state.nativeBits!=32&&state.nativeBits!=64)||state.previewPercent<1||state.previewPercent>100||
        state.aspectWidth<0||state.aspectHeight<0||state.aspectWidth>16384||state.aspectHeight>16384||
        ((state.aspectWidth==0)!=(state.aspectHeight==0)))return false;
    if(state.renderWidth<1||state.renderWidth>16384||state.renderHeight<1||state.renderHeight>16384||state.renderResMultiplier<1||state.renderResMultiplier>10||state.iterations<1||state.iterations>65535||state.outGradCount<0||state.outGradCount>4096||state.lakeGradCount<0||state.lakeGradCount>4096)return false;
    uint64_t exportW=uint64_t(state.renderWidth)*state.renderResMultiplier,exportH=uint64_t(state.renderHeight)*state.renderResMultiplier;
    if(exportW>16384||exportH>16384||exportW*exportH>67108864)return false;
    if(state.mode!=2&&state.mode!=4&&state.mode!=8)return false;
    if(state.orbit.ifsChains<0||state.orbit.ifsChains>100000000||state.orbit.ifsColor<0||state.orbit.ifsColor>2||state.orbit.ifsSampling<0||state.orbit.ifsSampling>2||!(state.orbit.whitePercentile>=.5&&state.orbit.whitePercentile<=1)||!(state.orbit.vibrancy>=0&&state.orbit.vibrancy<=1)||(state.render_type==RenderType::IFS&&state.exact.fractionBits))return false;
    if(int(state.render_type)>3 || (state.exact.fractionBits!=0&&state.exact.fractionBits!=128&&state.exact.fractionBits!=256&&state.exact.fractionBits!=512))return false;
    if(!std::isfinite(state.zoom)||state.zoom<=0||!std::isfinite(state.escapeRadius)||state.escapeRadius<=0||
        !std::isfinite(state.offsetX)||!std::isfinite(state.offsetY))return false;
    if(state.orbit.samples<1||state.orbit.samples>1024||state.orbit.filter<0||state.orbit.filter>2||state.orbit.burnIn<0||
        (state.render_type!=RenderType::Normal&&state.orbit.burnIn>=state.iterations)||
        !std::isfinite(state.orbit.gamma)||state.orbit.gamma<=0||!std::isfinite(state.orbit.exposure)||state.orbit.exposure<=0)return false;
    try{validateExactState(state);}catch(...){return false;}
    state.needsRender = true;
    state.cpuThreads=destination.cpuThreads;state.realtimeExpression=destination.realtimeExpression;
    state.winWidth=destination.winWidth;state.winHeight=destination.winHeight;state.showGUI=destination.showGUI;
    state.texW=destination.texW;state.texH=destination.texH;state.texAspect=destination.texAspect;state.texZoom=destination.texZoom;state.texOffsetX=destination.texOffsetX;state.texOffsetY=destination.texOffsetY;
    destination=std::move(state);
    return true;
}













inline bool save_png_with_json(const std::string& filename, const std::vector<unsigned char>& rgba, unsigned w, unsigned h, const std::string& json) {
    lodepng::State state;
    
    lodepng_add_text(&state.info_png, "Parameters", json.c_str());

    std::vector<unsigned char> buffer;
    unsigned error = lodepng::encode(buffer, rgba, w, h, state);
    
    if (!error) {
        error = lodepng::save_file(buffer, filename);
    }

    if (error) {
        // Optional: log error lodepng_error_text(error)
        return false;
    }
    return true;
}

inline std::string load_json_from_png(const std::string& filename) {
    lodepng::State state;
    std::vector<unsigned char> buffer;
    std::vector<unsigned char> dummy_pixels; // We won't actually fill this
    unsigned w, h;

    unsigned error = lodepng::load_file(buffer, filename);
    if (error) return "";

    state.decoder.color_convert = 0; 
    state.decoder.read_text_chunks = 1; // Ensure this is on

    // Decode the header and chunks. Since we use the state, it will fill text_num.
    error = lodepng::decode(dummy_pixels, w, h, state, buffer);
    if (error) return "";

    for (size_t i = 0; i < state.info_png.text_num; ++i) {
        if (std::string(state.info_png.text_keys[i]) == "Parameters") {
            return std::string(state.info_png.text_strings[i]);
        }
    }

    return "";
}

inline bool loadInputState(AppState& state_, const std::string& path) {
    if (path.empty()) return true;

    if (!std::filesystem::exists(path)) {
        printf("File not found: %s\n", path.c_str());
        return false;
    }

    if (endsWith(path, ".png")) {
        std::string json = load_json_from_png(path);
        //printf("JSON included in IMG Metadata: %s\n", json.c_str());
        if (json.empty()) {
            printf("Failed to extract JSON from PNG\n");
            return false;
        }
        return LoadState(state_, json, false);
    }

    return LoadState(state_, path, true);
}


inline std::string MakeTimestampFilename(
    const std::string& folder,
    const std::string& prefix = "fractal",
    const std::string& extension = "png"
) {
    auto now = std::chrono::system_clock::now();
    auto tt  = std::chrono::system_clock::to_time_t(now);

    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()
    ) % 1000;

    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &tt);
#else
    localtime_r(&tt, &tm);
#endif

    std::ostringstream ss;
    ss << prefix << '_'
       << std::setfill('0')
       << std::setw(4) << (tm.tm_year + 1900)
       << std::setw(2) << (tm.tm_mon + 1)
       << std::setw(2) << tm.tm_mday
       << '_'
       << std::setw(2) << tm.tm_hour
       << std::setw(2) << tm.tm_min
       << std::setw(2) << tm.tm_sec
       << '_'
       << std::setw(3) << ms.count()
       << '.' << extension;

    return (std::filesystem::path(folder) / ss.str()).string();
}
