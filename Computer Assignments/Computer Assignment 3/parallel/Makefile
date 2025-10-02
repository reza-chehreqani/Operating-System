all: VoiceFilters.out

VoiceFilters.out: main.cpp ReadWrite.cpp
	g++ -std=c++11 -o VoiceFilters.out main.cpp -lsndfile

clean:
	rm -f VoiceFilters.out output*.wav
