#pragma once

#include "NeuralPlatform.h"
#include "NeuralTypes.h"

#include <filesystem>
#include <fstream>
#include <functional>
#include <istream>
#include <mutex>
#include <string>
#include <vector>

namespace Evaluation {


struct EmptyLoadArgs
{
    bool operator==(const EmptyLoadArgs &) const { return true; }
};



template <typename WeightType_, typename LoadArgs_ = EmptyLoadArgs>
struct WeightLoader
{
    typedef WeightType_ WeightType;
    typedef LoadArgs_   LoadArgs;

    virtual LargePagePtr<WeightType> load(std::istream &is, LoadArgs args) = 0;



    virtual bool needsBinaryStream() const { return true; }
};


template <typename WeightType_>
struct PlainBinaryWeightLoader : WeightLoader<WeightType_>
{
    using typename WeightLoader<WeightType_>::WeightType;
    using typename WeightLoader<WeightType_>::LoadArgs;

    LargePagePtr<WeightType> load(std::istream &is, LoadArgs args) override
    {
        auto weight = make_unique_large_page<WeightType>();
        is.read(reinterpret_cast<char *>(weight.get()), sizeof(WeightType));
        if (is && is.peek() == std::ios::traits_type::eof())
            return std::move(weight);
        else
            return nullptr;
    }
};


struct StandardHeader
{
    uint32_t          archHash;
    std::vector<Rule> supportedRules;
    std::vector<int>  supportedBoardSizes;
    std::string       description;
};


template <typename BaseLoader>
struct StandardHeaderParserWarpper : BaseLoader
{
    using typename BaseLoader::LoadArgs;
    using typename BaseLoader::WeightType;

    template <typename... Args>
    StandardHeaderParserWarpper(Args... args) : BaseLoader(std::forward<Args>(args)...)
    {}

    void setHeaderValidator(std::function<bool(StandardHeader)> validator)
    {
        headerValidator = std::move(validator);
    }

    void setHeaderReader(std::function<void(StandardHeader, LoadArgs &)> reader)
    {
        headerReader = std::move(reader);
    }

    LargePagePtr<WeightType> load(std::istream &is, LoadArgs args) override
    {
        struct RawHeaderData
        {
            uint32_t magic;
            uint32_t arch_hash;

            uint32_t rule_mask;
            uint32_t boardsize_mask;

            uint32_t desc_len;
        } headerData;

        if (!is.read(reinterpret_cast<char *>(&headerData), sizeof(RawHeaderData))
            || headerData.magic != 0xacd8cc6a)
            return nullptr;


        const auto descriptionStart = is.tellg();
        if (descriptionStart == std::istream::pos_type(-1)
            || !is.seekg(0, std::ios::end))
            return nullptr;
        const auto end = is.tellg();
        if (end < descriptionStart || end - descriptionStart < headerData.desc_len
            || !is.seekg(descriptionStart))
            return nullptr;


        if (headerValidator) {
            std::string description(static_cast<size_t>(headerData.desc_len) + 1, '\0');
            if (!is.read(description.data(), headerData.desc_len))
                return nullptr;
            auto header = StandardHeader {headerData.arch_hash,
                                          parseRuleMask(headerData.rule_mask),
                                          parseBoardSizeMask(headerData.boardsize_mask),
                                          std::move(description)};
            if (!headerValidator(header))
                return nullptr;
            if (headerReader)
                headerReader(header, args);
        }
        else {
            is.ignore(headerData.desc_len);
        }

        return BaseLoader::load(is, args);
    }

private:
    std::function<bool(StandardHeader)>             headerValidator;
    std::function<void(StandardHeader, LoadArgs &)> headerReader;

    static std::vector<Rule> parseRuleMask(uint32_t ruleMask)
    {
        std::vector<Rule> rules;
        if (ruleMask & 0x1)
            rules.push_back(FREESTYLE);
        if (ruleMask & 0x2)
            rules.push_back(STANDARD);
        if (ruleMask & 0x4)
            rules.push_back(RENJU);
        return rules;
    }

    static std::vector<int> parseBoardSizeMask(uint32_t boardSizeMask)
    {
        std::vector<int> boardSizes;
        for (int i = 0; i < 32; i++) {
            if ((boardSizeMask >> i) & 0x1)
                boardSizes.push_back(i + 1);
        }
        return boardSizes;
    }
};


template <typename WeightLoader>
class WeightRegistry
{
public:
    typedef WeightLoader                Loader;
    typedef typename Loader::WeightType WeightType;
    typedef typename Loader::LoadArgs   LoadArgs;

    WeightType *loadWeightFromFile(Loader               &loader,
                                   std::filesystem::path filepath,
                                   Numa::NumaNodeId      numaNodeId,
                                   LoadArgs              loadArgs = {});

    void unloadWeight(WeightType *weight);

private:
    struct LoadedWeight
    {
        LargePagePtr<WeightType> weight;
        size_t                   refCount;
        std::filesystem::path    filepath;
        Numa::NumaNodeId         numaNodeId;
        LoadArgs                 loadArgs;
    };



    std::vector<LoadedWeight> weightPool;


    std::mutex poolMutex;
};

template <typename WeightLoader>
inline typename WeightRegistry<WeightLoader>::WeightType *
WeightRegistry<WeightLoader>::loadWeightFromFile(
    typename WeightRegistry<WeightLoader>::Loader  &loader,
    std::filesystem::path                           filepath,
    Numa::NumaNodeId                                numaNodeId,
    typename WeightRegistry<WeightLoader>::LoadArgs loadArgs)
{
    std::lock_guard<std::mutex> lock(poolMutex);


    for (auto &w : weightPool) {
        if (w.filepath == filepath && w.loadArgs == loadArgs) {
            if (w.numaNodeId != numaNodeId) {


                auto copiedWeight = make_unique_large_page<WeightType>(*w.weight);


                if (copiedWeight) {
                    auto copiedWeightPtr = copiedWeight.get();
                    weightPool.push_back(
                        {std::move(copiedWeight), 1, filepath, numaNodeId, std::move(loadArgs)});
                    return copiedWeightPtr;
                }
            }

            w.refCount++;
            return w.weight.get();
        }
    }


    std::ios_base::openmode mode = std::ios::in;
    if (loader.needsBinaryStream())
        mode = mode | std::ios::binary;
    std::ifstream fileStream(filepath, mode);

    if (!fileStream.is_open())
        return nullptr;


    auto weight = loader.load(fileStream, loadArgs);
    if (!weight)
        return nullptr;


    auto weightPtr = weight.get();
    weightPool.push_back({std::move(weight), 1, filepath, numaNodeId, std::move(loadArgs)});
    return weightPtr;
}

template <typename WeightLoader>
inline void WeightRegistry<WeightLoader>::unloadWeight(
    typename WeightRegistry<WeightLoader>::WeightType *weight)
{
    std::lock_guard<std::mutex> lock(poolMutex);

    for (size_t i = 0; i < weightPool.size(); i++) {
        if (weightPool[i].weight.get() == weight) {
            if (--weightPool[i].refCount == 0)
                weightPool.erase(weightPool.begin() + i);
            return;
        }
    }
}

}
