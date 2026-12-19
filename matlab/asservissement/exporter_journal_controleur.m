%% exporter_journal_controleur.m
% Exporte le journal de Controleur_R5 (bloc To Workspace « journal_ctrl ») vers
% ps_r5_controle/test_pc/journal_controleur.csv, pour le banc d'essai du code C.
% À lancer après une simulation de asservissement_cascade.slx.
%
% Branchement du Mux dans le modèle (une ligne toutes les Ts_courant) :
%   1 wL_ref   2 wm   3 ia   4 iL_neg   5 wL   6 d (sortie de Controleur_R5, donc APRÈS le 1/z)
% Colonnes du CSV attendues par rejouer.c :
%   wL_ref, wL, wm, ia, iL_neg, d calculé (AVANT le 1/z)

if exist('out', 'var') && any(strcmp(out.who, 'journal_ctrl'))
    J = out.journal_ctrl;          % simulation lancée avec Run (sortie unique « out »)
else
    J = journal_ctrl;
end
if isa(J, 'timeseries')            % format par défaut du bloc To Workspace
    J = squeeze(J.Data);
end

% Remise dans l'ordre de rejouer.c
J = [J(:,1) J(:,5) J(:,2) J(:,3) J(:,4) J(:,6)];

% La sortie d de Controleur_R5 passe par le 1/z : à l'instant k elle vaut le d calculé à k-1.
% Le d calculé à l'instant k est donc la valeur enregistrée à k+1.
J = [J(1:end-1, 1:5) J(2:end, 6)];

dossier = fullfile(fileparts(mfilename('fullpath')), '..', '..', 'ps_r5_controle', 'test_pc');
fichier = fullfile(dossier, 'journal_controleur.csv');
writematrix(J, fichier);
fprintf('%d lignes écrites dans %s\n', size(J, 1), fichier);
