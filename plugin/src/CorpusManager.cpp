#include "CorpusManager.h"

#include "cs/analysis/Resampler.h"

namespace cs
{

namespace
{

// Un gestore per chiamata: costa poco e non lascia oggetti JUCE statici (leak detector).
std::unique_ptr<juce::AudioFormatManager> makeFormatManager()
{
    auto m = std::make_unique<juce::AudioFormatManager>();
    m->registerBasicFormats();
    return m;
}

} // namespace

std::shared_ptr<CorpusFile> loadCorpusFile(const juce::File& file, double workingSampleRate, juce::String* error,
                                           const std::atomic<bool>* abort)
{
    const auto fm = makeFormatManager();
    std::unique_ptr<juce::AudioFormatReader> reader(fm->createReaderFor(file));
    if (reader == nullptr)
    {
        if (error)
            *error = "Cannot read audio file: " + file.getFullPathName();
        return nullptr;
    }

    const auto numSamples = (int) juce::jmin<juce::int64>(reader->lengthInSamples, std::numeric_limits<int>::max());
    const int numChannels = (int) reader->numChannels;
    juce::AudioBuffer<float> buf(numChannels, numSamples);
    reader->read(&buf, 0, numSamples, 0, true, true);

    auto f = std::make_shared<CorpusFile>();
    f->path = file.getFullPathName().toStdString();
    f->name = file.getFileNameWithoutExtension().toStdString();
    f->originalSampleRate = reader->sampleRate;
    std::function<bool()> shouldAbort;
    if (abort)
        shouldAbort = [abort] { return abort->load(); };

    for (int ch = 0; ch < numChannels; ++ch)
    {
        std::vector<float> in(buf.getReadPointer(ch), buf.getReadPointer(ch) + numSamples);
        auto out = analysis::resample(in, reader->sampleRate, workingSampleRate, {}, shouldAbort);
        if (abort && abort->load())
            return nullptr;
        f->channels.push_back(std::move(out));
    }
    return f;
}

juce::Array<juce::File> audioFilesInFolder(const juce::File& folder)
{
    auto files = folder.findChildFiles(juce::File::findFiles, false, makeFormatManager()->getWildcardForAllFormats());
    files.sort();
    return files;
}

CorpusManager::CorpusManager() : juce::Thread("Corpus analysis")
{
    current = std::make_shared<Corpus>(workingRate);
    startThread(juce::Thread::Priority::low);
}

CorpusManager::~CorpusManager()
{
    abort();
    signalThreadShouldExit();
    jobAvailable.signal();
    stopThread(10000);
}

void CorpusManager::setWorkingSampleRate(double sampleRate)
{
    {
        const juce::ScopedLock sl(lock);
        if (sampleRate <= 0.0 || juce::approximatelyEqual(sampleRate, workingRate))
            return;
        workingRate = sampleRate;
    }
    // Ricarica tutti i file alla nuova frequenza, conservando grani e descrittori.
    enqueue([this, sampleRate](Corpus& c) {
        Corpus fresh(sampleRate);
        for (int v = 0; v < kNumVoices; ++v)
        {
            if (c.voice(v).files.empty())
                continue;
            const auto j = c.voiceToJson(v);
            if (!loadVoiceFromJson(fresh, v, j))
                return false;
        }
        c = std::move(fresh);
        return true;
    });
}

double CorpusManager::getWorkingSampleRate() const
{
    const juce::ScopedLock sl(lock);
    return workingRate;
}

void CorpusManager::importFiles(int voice, const juce::Array<juce::File>& files, ImportMode mode)
{
    enqueue([this, voice, files, mode](Corpus& c) {
        std::vector<std::shared_ptr<const CorpusFile>> loaded;
        for (int i = 0; i < files.size(); ++i)
        {
            juce::String err;
            auto f = loadCorpusFile(files[i], c.workingSampleRate(), &err, &progress.abort);
            if (progress.abort.load())
                return false;
            if (f == nullptr)
                addError(err);
            else
                loaded.push_back(std::move(f));
            progress.fraction.store(double(i + 1) / double(files.size()));
        }
        if (loaded.empty() && mode == ImportMode::Add)
            return false;
        c.importFiles(voice, std::move(loaded), mode);
        return true;
    });
}

void CorpusManager::importFolder(int voice, const juce::File& folder, ImportMode mode)
{
    importFiles(voice, audioFilesInFolder(folder), mode);
}

void CorpusManager::analyzeVoice(int voice, const analysis::SegmentationSettings& settings,
                                 const analysis::AnalysisSettings& analysis)
{
    enqueue([this, voice, settings, analysis](Corpus& c) { return c.analyzeVoice(voice, settings, analysis, &progress); });
}

void CorpusManager::analyzeAll(const analysis::SegmentationSettings& settings,
                               const analysis::AnalysisSettings& analysis)
{
    for (int v = 0; v < kNumVoices; ++v)
        enqueue([this, v, settings, analysis](Corpus& c) {
            if (c.voice(v).files.empty())
                return false;
            return c.analyzeVoice(v, settings, analysis, &progress);
        });
}

void CorpusManager::editUnit(int voice, int index, const UnitEdit& edit, bool snapToZero)
{
    enqueue([voice, index, edit, snapToZero](Corpus& c) { return c.editUnit(voice, index, edit, snapToZero); });
}

void CorpusManager::clearVoice(int voice)
{
    enqueue([voice](Corpus& c) {
        c.clearVoice(voice);
        return true;
    });
}

void CorpusManager::clearAll()
{
    enqueue([](Corpus& c) {
        c.clear();
        return true;
    });
}

void CorpusManager::readVoiceJson(int voice, const juce::File& jsonFile)
{
    enqueue([this, voice, jsonFile](Corpus& c) {
        std::string err;
        const auto j = json::parse(jsonFile.loadFileAsString().toStdString(), &err);
        if (!j)
        {
            addError("Invalid corpus JSON " + jsonFile.getFullPathName() + ": " + juce::String(err));
            return false;
        }
        return loadVoiceFromJson(c, voice, *j);
    });
}

bool CorpusManager::writeVoiceJson(int voice, const juce::File& jsonFile) const
{
    const auto c = snapshot();
    return jsonFile.replaceWithText(juce::String(c->voiceToJson(voice).dump()));
}

bool CorpusManager::loadVoiceFromJson(Corpus& c, int voice, const json::Value& j)
{
    std::vector<std::shared_ptr<const CorpusFile>> files;
    for (const auto& path : Corpus::filePathsInJson(j))
    {
        juce::String err;
        auto f = loadCorpusFile(juce::File(juce::String(path)), c.workingSampleRate(), &err, &progress.abort);
        if (progress.abort.load())
            return false;
        if (f == nullptr)
        {
            addError(err);
            return false; // senza tutti i file i grani non corrispondono
        }
        files.push_back(std::move(f));
    }
    c.importFiles(voice, std::move(files), ImportMode::Replace);
    std::string err;
    if (!c.voiceFromJson(voice, j, &err))
    {
        addError(juce::String(err));
        c.clearVoice(voice);
        return false;
    }
    return true;
}

void CorpusManager::abort()
{
    const juce::ScopedLock sl(lock);
    queue.clear();
    progress.abort.store(true);
}

bool CorpusManager::isBusy() const
{
    return busy.load();
}

double CorpusManager::getProgress() const
{
    return progress.fraction.load();
}

bool CorpusManager::waitUntilIdle(int timeoutMs) const
{
    return idleEvent.wait(timeoutMs);
}

std::shared_ptr<const Corpus> CorpusManager::snapshot() const
{
    const juce::ScopedLock sl(lock);
    return current;
}

juce::StringArray CorpusManager::getLastErrors() const
{
    const juce::ScopedLock sl(lock);
    return errors;
}

void CorpusManager::addError(const juce::String& e)
{
    const juce::ScopedLock sl(lock);
    errors.add(e);
}

void CorpusManager::enqueue(Job job)
{
    const juce::ScopedLock sl(lock);
    queue.push_back(std::move(job));
    idleEvent.reset();
    jobAvailable.signal();
}

void CorpusManager::publish(const Corpus& c)
{
    auto snap = std::make_shared<const Corpus>(c);
    {
        const juce::ScopedLock sl(lock);
        current = snap;
    }
    if (onCorpusChanged)
        onCorpusChanged(snap);
}

void CorpusManager::run()
{
    while (!threadShouldExit())
    {
        Job job;
        std::shared_ptr<const Corpus> base;
        {
            const juce::ScopedLock sl(lock);
            if (!queue.empty())
            {
                job = std::move(queue.front());
                queue.pop_front();
                base = current;
                busy.store(true);
                progress.abort.store(false);
                progress.fraction.store(0.0);
                errors.clear();
            }
            else
            {
                busy.store(false);
                idleEvent.signal();
            }
        }
        if (!job)
        {
            jobAvailable.wait(200);
            continue;
        }

        Corpus work = *base;
        if (job(work) && !progress.abort.load())
            publish(work);
    }
}

void CorpusManager::writeState(juce::ValueTree& corpusNode) const
{
    const auto c = snapshot();
    for (int v = 0; v < kNumVoices && v < corpusNode.getNumChildren(); ++v)
    {
        auto node = corpusNode.getChild(v);
        if (c->voice(v).files.empty())
            node.removeProperty("json", nullptr);
        else
            node.setProperty("json", juce::String(c->voiceToJson(v).dump(0)), nullptr);
    }
}

void CorpusManager::readState(const juce::ValueTree& corpusNode)
{
    std::vector<std::pair<int, std::string>> voices;
    for (int v = 0; v < kNumVoices && v < corpusNode.getNumChildren(); ++v)
    {
        const auto text = corpusNode.getChild(v).getProperty("json").toString();
        if (text.isNotEmpty())
            voices.emplace_back(v, text.toStdString());
    }
    abort();
    enqueue([this, voices](Corpus& c) {
        c.clear();
        for (const auto& [v, text] : voices)
        {
            std::string err;
            const auto j = json::parse(text, &err);
            if (!j)
            {
                addError("Invalid corpus state for voice " + juce::String(v + 1) + ": " + juce::String(err));
                continue;
            }
            loadVoiceFromJson(c, v, *j);
            if (progress.abort.load())
                return false;
        }
        return true;
    });
}

} // namespace cs
