// Milestone 4: selezione kNN (§2.4) e scelta fra i candidati (camu.random).

#include "cs/synth/Knn.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <set>

using namespace cs::synth;
using Catch::Approx;

namespace
{
// 2 colonne: c0 = 0,1,2,…,n-1 ; c1 = 100 × (n-1-i) (scala diversa, ordine inverso)
GrainCorpus lineCorpus(int n)
{
    GrainCorpus c;
    c.numDescr = 2;
    for (int i = 0; i < n; ++i)
    {
        GrainUnit u;
        u.beginSample = i * 100;
        u.endSample = u.beginSample + 100;
        c.units.push_back(u);
        c.descr.push_back(float(i));
        c.descr.push_back(100.0f * float(n - 1 - i));
    }
    return c;
}

struct Query
{
    KnnIndex knn;
    GrainCorpus corpus;
    std::vector<int> out;
    std::vector<float> dist;
    explicit Query(GrainCorpus c) : corpus(std::move(c))
    {
        knn.build(corpus);
        out.assign(size_t(corpus.numUnits()), -1);
        dist.assign(size_t(corpus.numUnits()), 0.0f);
    }
    int run(float t0, float radiusPercent, int k, float w1 = 0.0f)
    {
        const float target[2] = { t0, 0.0f };
        const float weights[2] = { 1.0f, w1 };
        return knn.query(corpus, target, weights, radiusPercentToSigma(radiusPercent), k, out.data(), dist.data());
    }
};
} // namespace

TEST_CASE("kNN: le quattro combinazioni di Radius e Neighbors (§8.6)", "[synth][knn]")
{
    // 21 grani su c0 = 0…20: deviazione standard = sqrt((21²-1)/12) ≈ 6.055
    Query q(lineCorpus(21));
    const float sd = q.knn.columnStdDev(0);
    REQUIRE(sd == Approx(6.0553).epsilon(1e-3));

    SECTION("Radius 0, Neighbors 0: un solo candidato, il più vicino (ipotesi k = 1)")
    {
        REQUIRE(q.run(7.2f, 0.0f, 0) == 1);
        CHECK(q.out[0] == 7);
    }
    SECTION("Radius 0, Neighbors 5: i 5 più vicini, in ordine di distanza")
    {
        REQUIRE(q.run(10.0f, 0.0f, 5) == 5);
        CHECK(q.out[0] == 10);
        std::set<int> s(q.out.begin(), q.out.begin() + 5);
        CHECK(s == std::set<int> { 8, 9, 10, 11, 12 });
        CHECK(std::is_sorted(q.dist.begin(), q.dist.begin() + 5));
    }
    SECTION("Radius 10 %, Neighbors 0: tutti quelli nel raggio (0.4 deviazioni standard)")
    {
        // raggio = 0.4 × 6.055 ≈ 2.42 unità di c0: grani 8…12 intorno a 10
        const int n = q.run(10.0f, 10.0f, 0);
        REQUIRE(n == 5);
        std::set<int> s(q.out.begin(), q.out.begin() + n);
        CHECK(s == std::set<int> { 8, 9, 10, 11, 12 });
    }
    SECTION("Radius 10 %, Neighbors 3: al massimo 3 fra quelli nel raggio")
    {
        REQUIRE(q.run(10.0f, 10.0f, 3) == 3);
        std::set<int> s(q.out.begin(), q.out.begin() + 3);
        CHECK(s == std::set<int> { 9, 10, 11 });
    }
    SECTION("Radius piccolo senza grani dentro: lista vuota")
    {
        CHECK(q.run(10.5f, 1.0f, 0) == 0); // 0.04 σ ≈ 0.24 < 0.5
    }
}

TEST_CASE("kNN: colonne normalizzate per deviazione standard, grani inattivi esclusi", "[synth][knn]")
{
    auto c = lineCorpus(11);
    c.units[5].active = false;
    Query q(std::move(c));
    // Con peso anche su c1 (scala ×100) il più vicino resta quello giusto grazie alla normalizzazione.
    const float target[2] = { 3.0f, 700.0f }; // c1 = 100 × (10 - 3)
    const float weights[2] = { 1.0f, 1.0f };
    REQUIRE(q.knn.query(q.corpus, target, weights, 0.0f, 0, q.out.data(), q.dist.data()) == 1);
    CHECK(q.out[0] == 3);

    REQUIRE(q.run(5.0f, 0.0f, 0) == 1);
    CHECK((q.out[0] == 4 || q.out[0] == 6));
    CHECK(q.run(5.0f, 0.0f, 20) == 10);
}

TEST_CASE("kNN: asse −1…+1 riportato fra minimo e massimo della colonna", "[synth][knn]")
{
    Query q(lineCorpus(11));
    CHECK(q.knn.axisToValue(0, -1.0f) == Approx(0.0f));
    CHECK(q.knn.axisToValue(0, 0.0f) == Approx(5.0f));
    CHECK(q.knn.axisToValue(0, 1.0f) == Approx(10.0f));
    CHECK(q.knn.axisToValue(1, 1.0f) == Approx(1000.0f));
}

TEST_CASE("camu.random: first, random e urn", "[synth][knn]")
{
    CandidateChooser ch;
    ch.prepare(16);
    Random rng(1);
    const int list[5] = { 7, 3, 9, 1, 4 };
    ch.setCandidates(list, 5);
    CHECK(ch.nearest() == 7);

    ch.setMode(ChoiceMode::First);
    CHECK(ch.choose(rng) == 7);

    ch.setMode(ChoiceMode::Urn);
    for (int round = 0; round < 3; ++round)
    {
        std::multiset<int> drawn;
        for (int i = 0; i < 5; ++i)
            drawn.insert(ch.choose(rng));
        CHECK(drawn == std::multiset<int> { 1, 3, 4, 7, 9 }); // nessuna ripetizione finché l'urna non si svuota
    }

    ch.setMode(ChoiceMode::Random);
    std::set<int> seen;
    for (int i = 0; i < 200; ++i)
        seen.insert(ch.choose(rng));
    CHECK(seen.size() == 5);

    ch.clear();
    CHECK(ch.choose(rng) == -1);
}
