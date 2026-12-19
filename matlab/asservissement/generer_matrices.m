function generer_matrices(Ts_elec, Ts_meca, dossier_prof)
%GENERER_MATRICES  Discrétise les modèles d'état du buck et de la mécanique.
%
%   generer_matrices(Ts_elec, Ts_meca, dossier_prof)
%
%   Reprend la démarche des scripts fournis par l'enseignant (Matrix_GEN.m et
%   Matrix_mec.m) en rendant les pas de calcul paramétrables :
%     - modèle électrique (buck + induit) discrétisé au pas Ts_elec  -> BUCK.mat
%     - modèle mécanique (rotor, arbre, charge) discrétisé au pas Ts_meca -> MEC.mat
%   Les deux fichiers sont écrits dans le dossier de ce script.
%
%   dossier_prof : dossier contenant le circuit Buck_SPS.slx fourni par
%   l'enseignant (non versionné). Les matrices A, B, C, D du buck sont extraites
%   de ce circuit par power_analyze (Simscape Electrical).
%
%   Discrétisation : méthode de Tustin, comme dans les scripts d'origine.

dossier_sortie = fileparts(mfilename('fullpath'));

%% ---------------------------------------------------------------- Buck
% Paramètres lus par le circuit Buck_SPS.slx (noms imposés par ce circuit)
R    = 0.00908;   % résistance d'induit [ohm]
L    = 420e-6;    % inductance d'induit [H]
Lb   = 1e-4;      % inductance du filtre du buck [H]
Cb   = 30e-4;     % condensateur du filtre du buck [F]
Vdc  = 100;       % tension continue [V]
Roff = 1e6;       % résistance d'un interrupteur ouvert [ohm]
Ron  = 1e-3;      % résistance d'un interrupteur fermé [ohm]
Rsw  = [Roff Ron];

% Les paramètres d'un circuit Simulink sont lus dans l'espace de travail de base :
% on les y publie (une fonction a son propre espace de travail, invisible du circuit).
publier = @(nom, valeur) assignin('base', nom, valeur);
publier('R', R); publier('L', L); publier('Lb', Lb); publier('Cb', Cb); publier('Vdc', Vdc);

% 4 combinaisons (MOSFET, diode) : (0,0) (0,1) (1,0) (1,1), 0 = ouvert, 1 = fermé.
% L'ordre des blocs dans Aj, Bj, Cj, Dj est celui attendu par le modèle :
% mode = 2*gachette + diode, bloc k = lignes 3k+1 .. 3k+3.
combinaisons = [0 0; 0 1; 1 0; 1 1];

dossier_initial = pwd;
nettoyage = onCleanup(@() cd(dossier_initial));
cd(dossier_prof);

Aj = []; Bj = []; Cj = []; Dj = [];
for k = 1:size(combinaisons, 1)
    publier('R_sw1', Rsw(combinaisons(k,1) + 1));   % MOSFET
    publier('R_sw2', Rsw(combinaisons(k,2) + 1));   % diode
    sps   = power_analyze('Buck_SPS', 'structure');
    sysd  = c2d(ss(sps.A, sps.B, sps.C, sps.D), Ts_elec, 'tustin');
    Aj = [Aj; sysd.A]; Bj = [Bj; sysd.B]; %#ok<AGROW>
    Cj = [Cj; sysd.C]; Dj = [Dj; sysd.D]; %#ok<AGROW>
end
cd(dossier_initial);
save(fullfile(dossier_sortie, 'BUCK.mat'), 'Aj', 'Bj', 'Cj', 'Dj', 'Ts_elec');

%% ---------------------------------------------------------------- Mécanique
Jm  = 0.014;   % inertie du rotor [kg.m^2]
Jl  = 0.05;    % inertie de la charge [kg.m^2]
Bml = 0.25;    % amortissement de l'arbre [N.m.s/rad]
Ks  = 0.3;     % raideur de l'arbre [N.m/rad]

% États : [theta_m ; theta_L ; omega_m ; omega_L], entrée : couple net sur le rotor
Am = [ 0       0       1        0;
       0       0       0        1;
      -Ks/Jm   Ks/Jm  -Bml/Jm   Bml/Jm;
       Ks/Jl  -Ks/Jl   Bml/Jl  -Bml/Jl ];
Bm = [0; 0; 1/Jm; 0];
sysdm = c2d(ss(Am, Bm, eye(4), zeros(4,1)), Ts_meca, 'tustin');
Amd = sysdm.A; Bmd = sysdm.B;
save(fullfile(dossier_sortie, 'MEC.mat'), 'Amd', 'Bmd', 'Ts_meca');

fprintf('Matrices générées : buck à %g s, mécanique à %g s.\n', Ts_elec, Ts_meca);
end
