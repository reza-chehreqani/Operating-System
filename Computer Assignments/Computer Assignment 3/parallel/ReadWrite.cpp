#include <iostream>
#include <sndfile.h>
#include <vector>
#include <string>
#include <cstring>
#include <pthread.h>

struct ReadArgs {
    SNDFILE* inFile;
    std::vector<float>* data;
    int startIndex;
    int framesToRead;
};

struct WriteArgs {
    SNDFILE* outFile;
    const std::vector<float>* data;
    int startIndex;
    int framesToWrite;
};

void* parallelRead(void* args) {
    ReadArgs* readArgs = (ReadArgs*)args;
    sf_seek(readArgs->inFile, readArgs->startIndex, SEEK_SET);
    sf_readf_float(readArgs->inFile, readArgs->data->data() + readArgs->startIndex, readArgs->framesToRead);
    return nullptr;
}

void* parallelWrite(void* args) {
    WriteArgs* writeArgs = (WriteArgs*)args;
    sf_seek(writeArgs->outFile, writeArgs->startIndex, SEEK_SET);
    sf_writef_float(writeArgs->outFile, writeArgs->data->data() + writeArgs->startIndex, writeArgs->framesToWrite);
    return nullptr;
}

void readWavFile(const std::string& inputFile, std::vector<float>& data, SF_INFO& fileInfo, int numThreads) {
    std::memset(&fileInfo, 0, sizeof(fileInfo));

    SNDFILE* inFile = sf_open(inputFile.c_str(), SFM_READ, &fileInfo);
    if (!inFile) {
        std::cerr << "Error opening input file: " << sf_strerror(NULL) << std::endl;
        exit(1);
    }

    int totalFrames = fileInfo.frames;
    data.resize(totalFrames * fileInfo.channels);

    int chunkSize = (totalFrames + numThreads - 1) / numThreads;
    pthread_t threads[numThreads];
    std::vector<ReadArgs> threadArgs(numThreads);

    for (int i = 0; i < numThreads; ++i) {
        int startIndex = i * chunkSize * fileInfo.channels;
        int framesToRead = std::min(chunkSize, totalFrames - i * chunkSize);

        threadArgs[i] = {inFile, &data, startIndex, framesToRead};
        pthread_create(&threads[i], nullptr, parallelRead, &threadArgs[i]);
    }

    for (int i = 0; i < numThreads; ++i) {
        pthread_join(threads[i], nullptr);
    }

    sf_close(inFile);
}

void writeWavFile(const std::string& outputFile, const std::vector<float>& data, SF_INFO& fileInfo, int numThreads) {
    sf_count_t originalFrames = fileInfo.frames;

    SNDFILE* outFile = sf_open(outputFile.c_str(), SFM_WRITE, &fileInfo);
    if (!outFile) {
        std::cerr << "Error opening output file: " << sf_strerror(NULL) << std::endl;
        exit(1);
    }

    int chunkSize = (originalFrames + numThreads - 1) / numThreads;
    pthread_t threads[numThreads];
    std::vector<WriteArgs> threadArgs(numThreads);

    for (int i = 0; i < numThreads; ++i) {
        int startIndex = i * chunkSize * fileInfo.channels;
        int framesToWrite = std::min(chunkSize, static_cast<int>(originalFrames - i * chunkSize));

        threadArgs[i] = {outFile, &data, startIndex, framesToWrite};
        pthread_create(&threads[i], nullptr, parallelWrite, &threadArgs[i]);
    }

    for (int i = 0; i < numThreads; ++i) {
        pthread_join(threads[i], nullptr);
    }

    sf_close(outFile);
}
