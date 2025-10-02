#include <iostream>
#include <vector>
#include <cmath>
#include <complex>
#include <string>
#include <sndfile.h>
#include <chrono>

#include "ReadWrite.cpp"

using namespace std;

void applyReadWavFile(const string& inputFile) {
    SF_INFO fileInfo;
    vector<float> audioData;

    auto start = chrono::high_resolution_clock::now();

    readWavFile(inputFile, audioData, fileInfo);

    auto end = chrono::high_resolution_clock::now();

    chrono::duration<float, milli> duration = end - start;

    cout << "Read: " << duration.count() << " ms" << endl;
}

void applyBandPassFilter(const string& inputFile) {
    SF_INFO fileInfo;
    vector<float> audioData;

    readWavFile(inputFile, audioData, fileInfo);
    
    float deltaF = 500.0;
    float sampleRate = fileInfo.samplerate;
    
    int len = audioData.size();
    float freqStep = sampleRate / len; // Frequency resolution

    auto start = chrono::high_resolution_clock::now();

    for (int k = 0; k < len; ++k) {
        float f = k * freqStep;
        float H = (f * f) / (f * f + deltaF * deltaF); // Filter equation
        audioData[k] *= H;
    }

    auto end = chrono::high_resolution_clock::now();

    chrono::duration<float, milli> duration = end - start;

    cout << "Band-pass Filter: " << duration.count() << " ms" << endl;

    writeWavFile("output Band-pass Filter Serial.wav", audioData, fileInfo);
}

void applyNotchFilter(const string& inputFile) {
    SF_INFO fileInfo;
    vector<float> audioData;

    readWavFile(inputFile, audioData, fileInfo);
    
    float sampleRate = fileInfo.samplerate;
    float f0 = 1000.0;
    int n = 2;

    int len = audioData.size();
    float freqStep = sampleRate / len; // Frequency resolution

    auto start = chrono::high_resolution_clock::now();

    for (int k = 0; k < len; ++k) {
        float f = k * freqStep;
        float H = 1.0 / (pow(f / f0, 2 * n) + 1.0);  // Filter equation
        audioData[k] *= H;
    }

    auto end = chrono::high_resolution_clock::now();

    chrono::duration<float, milli> duration = end - start;

    cout << "Notch Filter: " << duration.count() << " ms" << endl;

    writeWavFile("output Notch Filter Serial.wav", audioData, fileInfo);
}

void applyFIRFilter(const string& inputFile) {
    SF_INFO fileInfo;
    vector<float> audioData;

    readWavFile(inputFile, audioData, fileInfo);

    // Define FIR filter coefficients
    vector<float> h = {0.1f, 0.15f, 0.5f, 0.15f, 0.1f};
    
    int M = h.size();
    int len = audioData.size();

    vector<float> filteredData(len, 0.0f);

    auto start = chrono::high_resolution_clock::now();

    // y[n] = sum(h[k] * x[n-k])
    for (int n = 0; n < len; ++n) {
        int k_max = min(n + 1, M);
        for (int k = 0; k < k_max; ++k) {
            filteredData[n] += h[k] * audioData[n - k];
        }
    }

    auto end = chrono::high_resolution_clock::now();

    chrono::duration<float, milli> duration = end - start;

    cout << "FIR Filter: " << duration.count() << " ms" << endl;

    writeWavFile("output Finite Impulse Response Serial.wav", filteredData, fileInfo);
}

void applyIIRFilter(const string& inputFile) {
    SF_INFO fileInfo;
    vector<float> audioData;

    readWavFile(inputFile, audioData, fileInfo);

    // Define IIR filter coefficients
    vector<float> b = {0.2929f, 0.2929f};
    vector<float> a = {1.0f, -0.4142f};

    int M = b.size();
    int N = a.size();
    int len = audioData.size();

    vector<float> filteredData(len, 0.0f);

    auto start = chrono::high_resolution_clock::now();

    for (int n = 0; n < len; ++n) {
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

    auto end = chrono::high_resolution_clock::now();

    chrono::duration<float, milli> duration = end - start;

    cout << "IIR Filter: " << duration.count() << " ms" << endl;

    writeWavFile("output Infinite Impulse Response Serial.wav", filteredData, fileInfo);
}

int main() {
    string inputFile;
    cout << "Enter the file path: ";
    cin >> inputFile;

    applyReadWavFile(inputFile);

    auto start = chrono::high_resolution_clock::now();

    applyBandPassFilter(inputFile);
    applyNotchFilter(inputFile);
    applyFIRFilter(inputFile);
    applyIIRFilter(inputFile);

    auto end = chrono::high_resolution_clock::now();

    chrono::duration<float, milli> duration = end - start;

    cout << "Execution: " << duration.count() << " ms" << endl;

    return 0;
}
