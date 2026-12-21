#pragma once
// =====================================================================================
// tests/nav_test_data.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 63 fix3: the made-up navigation data of the tests (airport "XQTS", region "ZZ"),
//   shared by the nav tests and the UI tests. No real navigation data is used or shipped.
// =====================================================================================

namespace mx::test_data
{

// A made-up airport at about 10.0 N, 20.0 E: one ILS with a transition and a missed
// approach, one RNAV with PRDAT levels, one SID and one STAR.
inline const char* const k_cifp = R"(SID:010,4,TESTA1,RW09, , , , ,    , ,   ,VA, , , , , ,      ,    ,    ,0900,    ,+,00500,     ,18000, ,   ,    ,   , , , , , , , , ;
SID:020,4,TESTA1,RW09,ALPHA,ZZ,P,C,EY  , ,   ,DF, , , , , ,      ,    ,    ,    ,    , ,     ,     ,     , ,   ,    ,   , , , , , , , , ;
SID:030,4,TESTA1,RW09,TSV,ZZ,D, ,VE  , ,   ,TF, , , , , ,      ,    ,    ,    ,    ,+,05000,     ,     ,-,250,    ,   , , , , , , , , ;
STAR:010,1,BRAVO2,TSV,TSV,ZZ,D, ,V   , ,   ,IF, , , , , ,      ,    ,    ,    ,    , ,     ,     ,18000, ,   ,    ,   , , , , , , , , ;
STAR:020,1,BRAVO2,TSV,BRAVO,ZZ,E,A,E   , ,   ,TF, , , , , ,      ,    ,    ,    ,    ,B,FL120,08000,     , ,   ,    ,   , , , , , , , , ;
APPCH:010,A,I09,TSV,TSV,ZZ,D, ,V   , ,   ,IF, , , , , ,      ,    ,    ,    ,    ,+,04000,     ,18000, ,   ,    ,   , , , , , ,0,N,S;
APPCH:020,A,I09,TSV,CHARL,ZZ,P,C,E  I, ,   ,TF, , , , , ,      ,    ,    ,0900,0100,+,03000,     ,     , ,   ,    ,   , , , , , ,0,N,S;
APPCH:010,I,I09, ,CHARL,ZZ,P,C,E  I, ,   ,IF, ,IXQT,ZZ,P,I,      ,2700,0080,    ,    ,J,03000,03000,18000, ,   ,    ,   , , , , , ,0,N,S;
APPCH:020,I,I09, ,DELTA,ZZ,P,C,E  F, ,   ,CF, ,IXQT,ZZ,P,I,      ,2700,0050,0900,0030,H,02500,02500,     , ,   ,-300,   , , , , , ,0,N,S;
APPCH:030,I,I09, ,RW09,ZZ,P,G,G  M, ,   ,CF, ,IXQT,ZZ,P,I,      ,2700,0001,0900,0050, ,00560,     ,     , ,   ,-300,   , , , , , ,0,N,S;
APPCH:040,I,I09, , , , , ,    ,R,   ,CA, , , , , ,      ,    ,    ,0900,    ,+,01500,     ,     , ,   ,    ,   , , , , , ,0,N,S;
APPCH:050,I,I09, ,TSV,ZZ,D, ,V  H, ,   ,DF, , , , , ,      ,    ,    ,    ,    ,+,04000,     ,     , ,   ,    ,   , , , , , ,0,N,S;
APPCH:060,I,I09, ,TSV,ZZ,D, ,V  H,R,   ,HM, , , , , ,      ,    ,    ,2700,T010,+,04000,     ,     , ,   ,    ,   , , , , , ,0,N,S;
APPCH:010,R,R09Y, ,CHARL,ZZ,P,C,E  I, ,   ,IF, , , , , ,      ,    ,    ,    ,    ,+,03000,     ,18000, ,   ,    ,   , , , , , ,A,J,S;
APPCH:020,R,R09Y, ,DELTA,ZZ,P,C,E  F, ,   ,TF, , , , , ,      ,    ,    ,0900,0050,+,02500,     ,     , ,   ,-300,   ,RW09,ZZ,P,G, ,A,J,S;
PRDAT:A,       LPV,A, LNAV/VNAV,A,      LNAV, ,   , ,   , ,   , ,   ,J,S;
APPCH:030,R,R09Y, ,RW09,ZZ,P,G,GY M, ,   ,TF, , , , , ,      ,    ,    ,0900,0050, ,00560,     ,     , ,   ,-300,   , , , , , ,A,J,S;
RWY:RW09 ,-0100,      ,00500, ,IXQT,1,   ;N10000000,E019550000,0000;
RWY:RW27 ,+0100,      ,00510, ,     ,0,   ;N10000000,E020050000,0000;
)";

inline const char* const k_fix = R"(I
1200 Version - data cycle 9901, build 1, metadata FixXP1200. Made up for the Mission-X tests.

 10.000000000   19.800000000  CHARL XQTS ZZ 2105431
 10.000000000   19.900000000  DELTA XQTS ZZ 2105431
 10.100000000   20.100000000  ALPHA XQTS ZZ 2105431
 10.300000000   20.300000000  BRAVO ENRT ZZ 2105431
 40.000000000  -70.000000000  BRAVO ENRT YY 2105431
 10.050000000   20.050000000  ALPHA ENRT QQ 2105431
99
)";

inline const char* const k_nav = R"(I
1200 Version - data cycle 9901, build 1, metadata NavXP1200. Made up for the Mission-X tests.

 3  10.200000000   20.200000000      500    11380   130      2.000  TSV ENRT ZZ TEST VOR-DME
12  10.200000000   20.200000000      500    11380   130      0.000  TSV ENRT ZZ TEST VOR-DME
 4  10.000000000   20.060000000      500    10910    18     90.000 IXQT XQTS ZZ RW09 ILS-cat-I
 2  10.150000000   19.700000000      500      350    25      0.000   XQ ENRT ZZ TEST NDB NDB
99
)";

inline const char* const k_msa = R"(I
1150 Version - data cycle 9901, build 1, metadata MSAXP1150. Made up for the Mission-X tests.

 1  XQTS ZZ XQTS M 180 045 25 000 000  0
 3   TSV ZZ XQTS M 090 052 25 270 038 25 000 000  0
)";

} // namespace mx::test_data
