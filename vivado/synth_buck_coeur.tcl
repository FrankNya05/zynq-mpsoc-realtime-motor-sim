# ------------------------------------------------------------------------------
# synth_buck_coeur.tcl  -  Projet GEI1093
# Synthese, placement et routage du coeur buck SEUL, pour repondre a deux
# questions : combien de ressources consomme-t-il, et tient-il les 10 ns ?
#
# Ne modifie aucun projet Vivado : tout se fait en memoire, puis les rapports
# sont ecrits dans le sous-dossier "rapports_synthese".
#
# Lancement (invite de commandes Windows) :
#   C:\Xilinx\Vivado\2022.2\bin\vivado.bat -mode batch -source <depot>\vivado\synth_buck_coeur.tcl
# ------------------------------------------------------------------------------
set dir  [file dirname [file normalize [info script]]]
set src  [file normalize [file join $dir .. fpga]]   ;# sources dans le depot : fpga/src et fpga/constraints
set out  [file join $dir rapports_synthese]
set part xczu1cg-sbva484-1-e
file mkdir $out

# 1) Sources et contrainte d'horloge
read_vhdl [list [file join $src src buck_coeffs_pkg.vhd] [file join $src src buck_coeur.vhd]]
read_xdc  [file join $src constraints buck_coeur_ooc.xdc]

# 2) Synthese du bloc seul (out_of_context : pas de broches physiques)
synth_design -top buck_coeur -part $part -mode out_of_context -retiming
report_utilization -file [file join $out utilisation_apres_synthese.rpt]

# 3) Placement et routage, pour obtenir des delais realistes
opt_design
place_design
phys_opt_design
route_design

# 4) Rapports
report_utilization    -file [file join $out utilisation.rpt]
report_timing_summary -file [file join $out timing.rpt]
report_timing -setup -max_paths 5 -file [file join $out chemins_critiques.rpt]

# 5) Resume
set wns  [get_property SLACK [lindex [get_timing_paths -setup -max_paths 1] 0]]
set ndsp [llength [get_cells -hierarchical -filter {REF_NAME == DSP48E2}]]
set nlut [llength [get_cells -hierarchical -filter {REF_NAME =~ LUT*}]]
set nreg [llength [get_cells -hierarchical -filter {REF_NAME =~ FD*}]]
set f [open [file join $out resume.txt] w]
puts $f "Coeur buck seul, $part, horloge 10 ns"
puts $f "Marge de timing la plus faible (WNS) : $wns ns"
puts $f "DSP48E2 : $ndsp sur 216"
puts $f "LUT     : $nlut sur 37440"
puts $f "Bascules: $nreg sur 74880"
close $f
puts "=================================================="
puts "RESUME : WNS = $wns ns ; DSP = $ndsp ; LUT = $nlut ; bascules = $nreg"
puts "Rapports ecrits dans $out"
puts "=================================================="
