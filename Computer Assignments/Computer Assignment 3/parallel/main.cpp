#include <iostream>
#include <vector>
#include <cmath>
#include <complex>
#include <string>
#include <sndfile.h>
#include <chrono>
#include <pthread.h>

#include "ReadWrite.cpp"

#define NUM_CPU_THREADS 7
#define NUM_IO_THREADS 2

using namespace std;

void applyReadWavFile(const string& inputFile) {
    SF_INFO fileInfo;
    vector<float> audioData;

    auto start = chrono::high_resolution_clock::now();

    readWavFile(inputFile, audioData, fileInfo, NUM_IO_THREADS);

    auto end = chrono::high_resolution_clock::now();

    chrono::duration<float, milli> duration = end - start;

    cout << "Read: " << duration.count() << " ms" << endl;
}

struct BandPassFilterArgs {
    vector<float>* audioData;
    float deltaF;
    int startIndex;
    int endIndex;
    float freqStep;
};

void* BandPassFilterThread(void* args) {
    BandPassFilterArgs* filterArgs = (BandPassFilterArgs*)args;
    auto& audioData = *(filterArgs->audioData);
    float deltaF = filterArgs->deltaF;
    int start = filterArgs->startIndex;
    int end = filterArgs->endIndex;
    float freqStep = filterArgs->freqStep;

    for (int k = start; k < end; ++k) {
        float f = k * freqStep;
        float H = (f * f) / (f * f + deltaF * deltaF);
        audioData[k] *= H;
    }

    return nullptr;
}

void applyBandPassFilter(const string& inputFile, int numThreads) {
    SF_INFO fileInfo;
    vector<float> audioData;

    readWavFile(inputFile, audioData, fileInfo, NUM_IO_THREADS);
    
    float deltaF = 500.0;
    float sampleRate = fileInfo.samplerate;
    
    int len = audioData.size();
    float freqStep = sampleRate / len;
    int chunkSize = (len + numThreads - 1) / numThreads;

    // Create threads
    pthread_t threads[numThreads];
    vector<BandPassFilterArgs> threadArgs(numThreads);

    auto start = chrono::high_resolution_clock::now();

    for (int i = 0; i < numThreads; ++i) {
        threadArgs[i] = {
            &audioData,
            deltaF,
            i * chunkSize,
            min((i + 1) * chunkSize, len),
            freqStep
        };
        pthread_create(&threads[i], nullptr, BandPassFilterThread, &threadArgs[i]);
    }

    for (int i = 0; i < numThreads; ++i) {
        pthread_join(threads[i], nullptr);
    }

    auto end = chrono::high_resolution_clock::now();

    chrono::duration<float, milli> duration = end - start;

    cout << "Band-pass Filter: " << duration.count() << " ms" << endl;

    writeWavFile("output Band-pass Filter Parallel.wav", audioData, fileInfo, NUM_IO_THREADS);
}

struct NotchFilterArgs {
    vector<float>* audioData;
    float f0;
    int n;
    int startIndex;
    int endIndex;
    float freqStep;
};

void* NotchFilterThread(void* args) {
    NotchFilterArgs* filterArgs = (NotchFilterArgs*)args;
    auto& audioData = *(filterArgs->audioData);
    float f0 = filterArgs->f0;
    int n = filterArgs->n;
    int start = filterArgs->startIndex;
    int end = filterArgs->endIndex;
    float freqStep = filterArgs->freqStep;

    for (int k = start; k < end; ++k) {
        float f = k * freqStep;
        float H = 1.0 / (pow(f / f0, 2 * n) + 1.0);
        audioData[k] *= H;
    }

    return nullptr;
}

void applyNotchFilter(const string& inputFile, int numThreads) {
    SF_INFO fileInfo;
    vector<float> audioData;

    readWavFile(inputFile, audioData, fileInfo, NUM_IO_THREADS);
    
    float sampleRate = fileInfo.samplerate;
    float f0 = 1000.0;
    int n = 2;

    int len = audioData.size();
    float freqStep = sampleRate / len;
    int chunkSize = (len + numThreads - 1) / numThreads;

    // Create threads
    pthread_t threads[numThreads];
    vector<NotchFilterArgs> threadArgs(numThreads);

    auto start = chrono::high_resolution_clock::now();

    for (int i = 0; i < numThreads; ++i) {
        threadArgs[i] = {
            &audioData,
            f0,
            n,
            i * chunkSize,
            min((i + 1) * chunkSize, len),
            freqStep
        };
        pthread_create(&threads[i], nullptr, NotchFilterThread, &threadArgs[i]);
    }

    for (int i = 0; i < numThreads; ++i) {
        pthread_join(threads[i], nullptr);
    }

    auto end = chrono::high_resolution_clock::now();

    chrono::duration<float, milli> duration = end - start;

    cout << "Notch Filter: " << duration.count() << " ms" << endl;

    writeWavFile("output Notch Filter Parallel.wav", audioData, fileInfo, NUM_IO_THREADS);
}

struct FIRFilterArgs {
    vector<float>* audioData;
    vector<float>* filteredData;
    vector<float>* h;
    int startIndex;
    int endIndex;
    int M;
};

void* FIRFilterThread(void* args) {
    FIRFilterArgs* filterArgs = (FIRFilterArgs*)args;
    auto& audioData = *(filterArgs->audioData);
    auto& filteredData = *(filterArgs->filteredData);
    auto& h = *(filterArgs->h);
    int start = filterArgs->startIndex;
    int end = filterArgs->endIndex;
    int M = filterArgs->M;

    // y[n] = sum(h[k] * x[n-k])
    for (int n = start; n < end; ++n) {
        int k_max = min(n + 1, M);
        for (int k = 0; k < k_max; ++k) {
            filteredData[n] += h[k] * audioData[n - k];
        }
    }

    return nullptr;
}

void applyFIRFilter(const string& inputFile, int numThreads) {
    SF_INFO fileInfo;
    vector<float> audioData;

    readWavFile(inputFile, audioData, fileInfo, NUM_IO_THREADS);

    // Define FIR filter coefficients
    vector<float> h = {0.1f, 0.15f, 0.5f, 0.15f, 0.1f};
    
    int M = h.size();
    int len = audioData.size();
    int chunkSize = (len + numThreads - 1) / numThreads;

    vector<float> filteredData(len, 0.0f);

    // Create threads
    pthread_t threads[numThreads];
    vector<FIRFilterArgs> threadArgs(numThreads);

    auto start = chrono::high_resolution_clock::now();

    for (int i = 0; i < numThreads; ++i) {
        threadArgs[i] = {
            &audioData,
            &filteredData,
            &h,
            i * chunkSize,
            min((i + 1) * chunkSize, len),
            M
        };
        pthread_create(&threads[i], nullptr, FIRFilterThread, &threadArgs[i]);
    }

    for (int i = 0; i < numThreads; ++i) {
        pthread_join(threads[i], nullptr);
    }

    auto end = chrono::high_resolution_clock::now();

    chrono::duration<float, milli> duration = end - start;

    cout << "FIR Filter: " << duration.count() << " ms" << endl;

    writeWavFile("output Finite Impulse Response Parallel.wav", filteredData, fileInfo, NUM_IO_THREADS);
}

struct IIRFilterArgs {
    vector<float>* audioData;
    vector<float>* filteredData;
    vector<float>* b;
    vector<float>* a;
    int startIndex;
    int endIndex;
    int M;
    int N;
};

void* IIRFilterThread(void* args) {
    IIRFilterArgs* filterArgs = (IIRFilterArgs*)args;
    auto& audioData = *(filterArgs->audioData);
    auto& filteredData = *(filterArgs->filteredData);
    auto& b = *(filterArgs->b);
    auto& a = *(filterArgs->a);
    int start = filterArgs->startIndex;
    int end = filterArgs->endIndex;
    int M = filterArgs->M;
    int N = filterArgs->N;

    for (int n = start; n < end; ++n) {
        // Feedforward part: b[k] * x[n-k]
        int k_max = min(n + 1, M);
        for (int k = 0; k < k_max; ++k) {
            filteredData[n] += b[k] * audioData[n - k];
        }

        // Feedback part: a[j] * y[n-j]
        int j_max = min(n + 1, N);
        for (int j = 1; j < j_max; ++j) {
            filteredData[n] -= a[j] * filteredData[n - j];
        }
    }

    return nullptr;
}

void applyIIRFilter(const string& inputFile, int numThreads) {
    SF_INFO fileInfo;
    vector<float> audioData;

    readWavFile(inputFile, audioData, fileInfo, NUM_IO_THREADS);

    // Define IIR filter coefficients
    vector<float> b = {0.2929f, 0.2929f};
    vector<float> a = {1.0f, -0.4142f};

    int M = b.size();
    int N = a.size();
    int len = audioData.size();
    int chunkSize = (len + numThreads - 1) / numThreads;

    vector<float> filteredData(len, 0.0f);

    // Create threads
    pthread_t threads[numThreads];
    vector<IIRFilterArgs> threadArgs(numThreads);

    auto start = chrono::high_resolution_clock::now();


    for (int i = 0; i < numThreads; ++i) {
        threadArgs[i] = {
            &audioData,
            &filteredData,
            &b,
            &a,
            i * chunkSize,
            min((i + 1) * chunkSize, len),
            M,
            N
        };
        pthread_create(&threads[i], nullptr, IIRFilterThread, &threadArgs[i]);
    }

    for (int i = 0; i < numThreads; ++i) {
        pthread_join(threads[i], nullptr);
    }

    auto end = chrono::high_resolution_clock::now();

    chrono::duration<float, milli> duration = end - start;

    cout << "IIR Filter: " << duration.count() << " ms" << endl;

    writeWavFile("output Infinite Impulse Response Parallel.wav", filteredData, fileInfo, NUM_IO_THREADS);
}

int main() {
    string inputFile;
    cout << "Enter the file path: ";
    cin >> inputFile;

    applyReadWavFile(inputFile);

    auto start = chrono::high_resolution_clock::now();

    applyBandPassFilter(inputFile, NUM_CPU_THREADS);
    applyNotchFilter(inputFile, NUM_CPU_THREADS);
    applyFIRFilter(inputFile, NUM_CPU_THREADS);
    applyIIRFilter(inputFile, NUM_CPU_THREADS);

    auto end = chrono::high_resolution_clock::now();

    chrono::duration<float, milli> duration = end - start;

    cout << "Execution: " << duration.count() << " ms" << endl;

    return 0;
}
