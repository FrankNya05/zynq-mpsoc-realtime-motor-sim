# buck_coeur_ooc.xdc
# Contrainte pour la synthese du coeur buck seul (hors du systeme complet).
# Horloge de 100 MHz : periode de 10 ns, comme pl_clk0 dans l'exemple fourni.
create_clock -name clk -period 10.000 [get_ports clk]
