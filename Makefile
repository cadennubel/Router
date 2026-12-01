#
# Makefile
# Computer Networking Programming Assignments
# Project 4: Routing
#
#  Created by Phillip Romig on 4/3/12.
#  Copyright 2012 Colorado School of Mines. All rights reserved.
#
USERNAME = cadennubel

CXX = g++
LD = g++
CXXFLAGS = -std=c++17 -g -Wall
LDFLAGS =

#
# You should be able to add object files here without changing anything else
#
TARGET = router
OBJ_FILES = ${TARGET}.o
INC_FILES = logging.h

#
# Any libraries we might need.
#
LIBRARYS =

${TARGET}: ${OBJ_FILES}
	${LD} ${LDFLAGS} ${OBJ_FILES} -o $@ ${LIBRARYS}

%.o : %.cpp ${INC_FILES}
	${CXX} -c ${CXXFLAGS} -o $@ $<

#
# Please remember not to submit objects or binarys.
#
clean:
	rm -f core ${TARGET} ${OBJ_FILES}

#
# Create the submission tarball in the format requested.
#
submit: clean
	rm -rf ${USERNAME} ${USERNAME}.tgz
	mkdir ${USERNAME}
	cp Makefile README.txt router.cpp logging.h ${USERNAME}
	tar zcf ${USERNAME}.tgz ${USERNAME}
