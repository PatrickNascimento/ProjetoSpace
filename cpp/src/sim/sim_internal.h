#pragma once
// sim_internal.h — declarações compartilhadas entre os componentes de src/sim/.
// Não fazem parte da API pública (sim.h): são detalhes que mais de um arquivo
// do módulo usam (helpers de física, passos internos, temporários).
#include "../sim.h"
#include <initializer_list>

// dynamics.cpp — cinemática relativa + limites geométricos de segurança
void   relTo(int id, Vec3& r, Vec3& v);
double segMinDist(double ax, double az, double bx, double bz, double cx, double cz);
double segMinDist3(double ax, double ay, double az, double bx, double by, double bz,
                   double cx, double cy, double cz);
bool   bhDiskHit(double rx, double ry, double rz, double rVis, double horiz);
bool   bhDiskSegHit(double ax, double ay, double az, double bx, double by, double bz,
                    double rVis, double horiz);

// temporários de vetor compartilhados (evitam alocação — como no JS)
extern Vec3 _r, _v, _up, _tmp, _look, _aimV, _perpV, _east, _fut, _pv1, _pv2;

// thermal.cpp — modelo térmico do casco (chamado por chunk dentro do simStep)
double starTempK(const WarpDest& d);
void   thermStep(double h);

// autopilot.cpp — teste de conjunto de fases
bool phaseIs(std::initializer_list<const char*> l);

// world.cpp — efemérides
void initBodies();
extern const double K_EM;
