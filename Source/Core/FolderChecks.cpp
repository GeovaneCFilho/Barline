#include "Core/FolderChecks.h"

#include "Core/Alignment.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>
#include <tuple>

namespace barline
{
namespace
{
// Valor mais comum; em caso de empate vence o que aparece primeiro (lista já ordenada por nome).
template <typename T, typename Range, typename Fn>
T mostCommon (const Range& items, Fn key)
{
    std::vector<std::pair<T, int>> counts;
    for (const auto& item : items)
    {
        const T k = key (item);
        auto it = std::find_if (counts.begin(), counts.end(), [&] (const auto& c) { return c.first == k; });
        if (it == counts.end())
            counts.push_back ({ k, 1 });
        else
            ++it->second;
    }
    auto best = counts.begin();
    for (auto it = counts.begin(); it != counts.end(); ++it)
        if (it->second > best->second)
            best = it;
    return best->first;
}

std::string fixed (double v, int digits)
{
    std::ostringstream o;
    o.setf (std::ios::fixed);
    o.precision (digits);
    o << v;
    return o.str();
}
std::string fmt1 (double v) { return fixed (v, 1); }
std::string fmt2 (double v) { return fixed (v, 2); }
} // namespace

const char* toString (IssueType type)
{
    switch (type)
    {
        case IssueType::Unreadable:         return "unreadable";
        case IssueType::EmptyFile:          return "empty_file";
        case IssueType::LengthMismatch:     return "length_mismatch";
        case IssueType::SampleRateMismatch: return "sample_rate_mismatch";
        case IssueType::BitDepthMismatch:   return "bit_depth_mismatch";
        case IssueType::Clipping:           return "clipping";
        case IssueType::Silent:             return "silent";
        case IssueType::Duplicate:          return "duplicate";
        case IssueType::DualMono:           return "dual_mono";
        case IssueType::MisalignedStart:    return "misaligned_start";
    }
    return "unknown";
}

std::vector<Issue> analyzeFolder (const std::vector<FileStats>& stemsIn, const FileStats* reference)
{
    std::vector<Issue> issues;
    auto add = [&] (const FileStats& s, IssueType t, std::string detail = {}) {
        issues.push_back ({ s.file, t, std::move (detail) });
    };

    std::vector<const FileStats*> stems;
    for (const auto& s : stemsIn)
        stems.push_back (&s);
    std::sort (stems.begin(), stems.end(), [] (auto* a, auto* b) { return a->file < b->file; });

    std::vector<const FileStats*> withAudio;
    for (auto* s : stems)
    {
        if (! s->readable)
            add (*s, IssueType::Unreadable, s->error);
        else if (s->frames == 0)
            add (*s, IssueType::EmptyFile);
        else
            withAudio.push_back (s);
    }

    if (! withAudio.empty())
    {
        const double commonDur = mostCommon<double> (withAudio, [] (auto* s) { return std::llround (s->durationS * 1000.0) / 1000.0; });
        const int commonRate = mostCommon<int> (withAudio, [] (auto* s) { return s->sampleRate; });
        const auto commonFmt = mostCommon<std::pair<int, bool>> (withAudio, [] (auto* s) { return std::make_pair (s->bitDepth, s->isFloat); });

        for (auto* s : withAudio)
        {
            if (std::fabs (s->durationS - commonDur) > kDurationToleranceS)
                add (*s, IssueType::LengthMismatch, fmt1 (s->durationS * 1000.0) + " ms vs " + fmt1 (commonDur * 1000.0) + " ms");
            if (s->sampleRate != commonRate)
                add (*s, IssueType::SampleRateMismatch, std::to_string (s->sampleRate) + " Hz vs " + std::to_string (commonRate) + " Hz");
            if (std::make_pair (s->bitDepth, s->isFloat) != commonFmt)
                add (*s, IssueType::BitDepthMismatch, std::to_string (s->bitDepth) + " bits vs " + std::to_string (commonFmt.first) + " bits");

            if (s->silent)
                add (*s, IssueType::Silent);
            else if (s->fullScaleSamples >= kClipMinSamples)
                add (*s, IssueType::Clipping, std::to_string (s->fullScaleSamples) + " amostras no fundo de escala");
            if (s->dualMono)
                add (*s, IssueType::DualMono);
        }

        std::map<std::string, std::vector<const FileStats*>> byHash;
        for (auto* s : withAudio)
            if (! s->silent)
                byHash[s->audioHash].push_back (s);
        for (const auto& [hash, group] : byHash)
        {
            if (group.size() < 2)
                continue;
            for (auto* s : group)
            {
                std::string others;
                for (auto* o : group)
                    if (o != s)
                        others += (others.empty() ? "" : ", ") + o->file;
                add (*s, IssueType::Duplicate, "igual a: " + others);
            }
        }

        if (reference != nullptr && reference->readable && ! reference->decimated.empty())
        {
            std::size_t maxLen = 0;
            for (auto* s : withAudio)
                maxLen = std::max (maxLen, s->decimated.size());
            const ReferenceCorrelator correlator (reference->decimated, maxLen);

            for (auto* s : withAudio)
            {
                if (s->silent || s->sampleRate != reference->sampleRate)
                    continue;
                const double rate = double (s->sampleRate) / double (kDecimation);
                const auto r = correlator.bestLag (s->decimated, long (kMisalignSearchS * rate));
                if (std::fabs (double (r.lag)) / rate > kMisalignToleranceS && r.ncc >= kMisalignMinNcc
                    && r.ncc > kMisalignPeakOverZero * std::max (r.ncc0, 0.0))
                    add (*s, IssueType::MisalignedStart, fmt1 (1000.0 * double (r.lag) / rate) + " ms (correlação " + fmt2 (r.ncc) + ")");
            }
        }
    }

    std::sort (issues.begin(), issues.end(), [] (const Issue& a, const Issue& b) {
        return std::tie (a.file, a.type) < std::tie (b.file, b.type);
    });
    return issues;
}

} // namespace barline
